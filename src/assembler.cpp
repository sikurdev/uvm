#include "uvm/assembler.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <istream>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace uvm {
namespace {

struct SourceLine {
    std::size_t number = 0;
    std::string text;
};

struct Label {
    std::uint32_t address = 0;
    std::size_t line = 0;
};

[[noreturn]] void fail(std::string_view source, std::size_t line, const std::string& message,
                       std::size_t column = 1) {
    throw AssembleError(std::string(source) + ':' + std::to_string(line) + ':' +
                        std::to_string(column) + ": " + message);
}

std::string trim(std::string value) {
    const auto not_space = [](unsigned char character) { return !std::isspace(character); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::string lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

std::string strip_comment(const SourceLine& line, std::string_view source) {
    char quote = 0;
    bool escaped = false;
    for (std::size_t index = 0; index < line.text.size(); ++index) {
        const char character = line.text[index];
        if (quote != 0 && escaped) {
            escaped = false;
            continue;
        }
        if (quote != 0 && character == '\\') {
            escaped = true;
            continue;
        }
        if (quote != 0 && character == quote) {
            quote = 0;
            continue;
        }
        if (quote == 0 && (character == '"' || character == '\'')) {
            quote = character;
            continue;
        }
        if (quote == 0 && character == ';') {
            return line.text.substr(0, index);
        }
    }
    if (quote != 0) {
        fail(source, line.number, "unterminated literal");
    }
    return line.text;
}

bool valid_identifier(std::string_view value) {
    if (value.empty() ||
        !(std::isalpha(static_cast<unsigned char>(value.front())) || value.front() == '_')) {
        return false;
    }
    return std::all_of(value.begin() + 1, value.end(), [](unsigned char character) {
        return std::isalnum(character) || character == '_';
    });
}

std::pair<std::string, std::string> split_label(const SourceLine& line, std::string text,
                                                std::string_view source) {
    char quote = 0;
    bool escaped = false;
    for (std::size_t index = 0; index < text.size(); ++index) {
        const char character = text[index];
        if (quote != 0 && escaped) {
            escaped = false;
            continue;
        }
        if (quote != 0 && character == '\\') {
            escaped = true;
            continue;
        }
        if (quote != 0 && character == quote) {
            quote = 0;
            continue;
        }
        if (quote == 0 && (character == '"' || character == '\'')) {
            quote = character;
            continue;
        }
        if (quote == 0 && character == ':') {
            auto label = trim(text.substr(0, index));
            if (!valid_identifier(label)) {
                fail(source, line.number, "invalid label: " + label);
            }
            return {label, trim(text.substr(index + 1))};
        }
    }
    return {"", trim(std::move(text))};
}

std::vector<std::string> tokenize(const SourceLine& line, const std::string& text,
                                  std::string_view source) {
    std::vector<std::string> tokens;
    for (std::size_t index = 0; index < text.size();) {
        const unsigned char character = static_cast<unsigned char>(text[index]);
        if (std::isspace(character)) {
            ++index;
            continue;
        }
        if (text[index] == ',' || text[index] == '[' || text[index] == ']' || text[index] == '+') {
            tokens.emplace_back(1, text[index++]);
            continue;
        }
        if (text[index] == '"' || text[index] == '\'') {
            const auto start = index++;
            const char quote = text[start];
            bool escaped = false;
            bool closed = false;
            while (index < text.size()) {
                const char current = text[index++];
                if (escaped) {
                    escaped = false;
                } else if (current == '\\') {
                    escaped = true;
                } else if (current == quote) {
                    closed = true;
                    break;
                }
            }
            if (!closed) {
                fail(source, line.number, "unterminated literal", start + 1);
            }
            tokens.push_back(text.substr(start, index - start));
            continue;
        }

        const auto start = index;
        while (index < text.size()) {
            const unsigned char current = static_cast<unsigned char>(text[index]);
            if (std::isspace(current) || text[index] == ',' || text[index] == '[' ||
                text[index] == ']' || text[index] == '+') {
                break;
            }
            ++index;
        }
        tokens.push_back(text.substr(start, index - start));
    }
    return tokens;
}

std::int64_t parse_integer(const std::string& token, const SourceLine& line,
                           std::string_view source) {
    if (token.size() >= 3 && token.front() == '\'' && token.back() == '\'') {
        const auto contents = token.substr(1, token.size() - 2);
        if (contents.size() == 1) {
            return static_cast<unsigned char>(contents.front());
        }
        if (contents.size() == 2 && contents.front() == '\\') {
            switch (contents.back()) {
            case 'n':
                return '\n';
            case 'r':
                return '\r';
            case 't':
                return '\t';
            case '0':
                return 0;
            case '\\':
                return '\\';
            case '\'':
                return '\'';
            default:
                break;
            }
        }
        fail(source, line.number, "invalid character literal: " + token);
    }

    std::string_view digits = token;
    bool negative = false;
    if (!digits.empty() && (digits.front() == '-' || digits.front() == '+')) {
        negative = digits.front() == '-';
        digits.remove_prefix(1);
    }

    int base = 10;
    if (digits.starts_with("0x") || digits.starts_with("0X")) {
        digits.remove_prefix(2);
        base = 16;
    }
    if (digits.empty()) {
        fail(source, line.number, "invalid integer: " + token);
    }

    std::uint64_t magnitude = 0;
    const auto [end, error] =
        std::from_chars(digits.data(), digits.data() + digits.size(), magnitude, base);
    const std::uint64_t negative_limit = std::uint64_t{1} << 63U;
    const std::uint64_t positive_limit =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    if (error != std::errc{} || end != digits.data() + digits.size() ||
        magnitude > (negative ? negative_limit : positive_limit)) {
        fail(source, line.number, "invalid or overflowing integer: " + token);
    }
    if (negative && magnitude == negative_limit) {
        return std::numeric_limits<std::int64_t>::min();
    }
    const auto signed_magnitude = static_cast<std::int64_t>(magnitude);
    return negative ? -signed_magnitude : signed_magnitude;
}

std::uint8_t parse_register(const std::string& token, const SourceLine& line,
                            std::string_view source) {
    if (token.size() < 2 || (token.front() != 'r' && token.front() != 'R')) {
        fail(source, line.number, "expected register, got: " + token);
    }
    const auto value = parse_integer(token.substr(1), line, source);
    if (value < 0 || value >= kRegisterCount) {
        fail(source, line.number, "register out of range: " + token);
    }
    return static_cast<std::uint8_t>(value);
}

void require_size(const std::vector<std::string>& tokens, std::size_t size, const SourceLine& line,
                  std::string_view source, const char* usage) {
    if (tokens.size() != size) {
        fail(source, line.number, std::string("expected: ") + usage);
    }
}

void require_token(const std::vector<std::string>& tokens, std::size_t index, const char* expected,
                   const SourceLine& line, std::string_view source) {
    if (tokens[index] != expected) {
        fail(source, line.number,
             "expected '" + std::string(expected) + "', got: " + tokens[index]);
    }
}

Instruction make_instruction(Opcode opcode, std::uint8_t a = 0, std::uint8_t b = 0,
                             std::uint8_t c = 0, std::int64_t immediate = 0) {
    return Instruction{static_cast<std::uint8_t>(opcode), a, b, c, immediate};
}

std::int64_t resolve_target(const std::string& token,
                            const std::unordered_map<std::string, Label>& labels,
                            std::size_t code_size, const SourceLine& line,
                            std::string_view source) {
    if (const auto found = labels.find(token); found != labels.end()) {
        return found->second.address;
    }
    if (valid_identifier(token)) {
        fail(source, line.number, "undefined label: " + token);
    }
    const auto target = parse_integer(token, line, source);
    if (target < 0 || static_cast<std::uint64_t>(target) >= code_size) {
        fail(source, line.number, "control-flow target out of range: " + token);
    }
    return target;
}

Instruction assemble_three_registers(Opcode opcode, const std::vector<std::string>& tokens,
                                     const SourceLine& line, std::string_view source,
                                     const char* usage) {
    require_size(tokens, 6, line, source, usage);
    require_token(tokens, 2, ",", line, source);
    require_token(tokens, 4, ",", line, source);
    return make_instruction(opcode, parse_register(tokens[1], line, source),
                            parse_register(tokens[3], line, source),
                            parse_register(tokens[5], line, source));
}

Instruction assemble_line(const std::vector<std::string>& tokens,
                          const std::unordered_map<std::string, Label>& labels,
                          std::size_t code_size, const SourceLine& line, std::string_view source) {
    const auto opcode = lowercase(tokens.front());
    if (opcode == "nop" || opcode == "halt" || opcode == "ret") {
        require_size(tokens, 1, line, source,
                     opcode == "nop" ? "nop" : (opcode == "halt" ? "halt" : "ret"));
        return make_instruction(opcode == "nop" ? Opcode::Nop
                                                : (opcode == "halt" ? Opcode::Halt : Opcode::Ret));
    }
    if (opcode == "movi") {
        require_size(tokens, 4, line, source, "movi rd, immediate");
        require_token(tokens, 2, ",", line, source);
        return make_instruction(Opcode::MovI, parse_register(tokens[1], line, source), 0, 0,
                                parse_integer(tokens[3], line, source));
    }
    if (opcode == "mov") {
        require_size(tokens, 4, line, source, "mov rd, rs");
        require_token(tokens, 2, ",", line, source);
        return make_instruction(Opcode::Mov, parse_register(tokens[1], line, source),
                                parse_register(tokens[3], line, source));
    }
    if (opcode == "load" || opcode == "store") {
        if (tokens.size() != 6 && tokens.size() != 8) {
            fail(source, line.number,
                 "expected: " + opcode + " register, [address_register + offset]");
        }
        require_token(tokens, 2, ",", line, source);
        require_token(tokens, 3, "[", line, source);
        const auto value_register = parse_register(tokens[1], line, source);
        const auto address_register = parse_register(tokens[4], line, source);
        std::int64_t offset = 0;
        if (tokens.size() == 6) {
            require_token(tokens, 5, "]", line, source);
        } else {
            if (tokens[5] != "+" && tokens[5] != "-") {
                fail(source, line.number, "expected '+' or '-' in memory operand");
            }
            require_token(tokens, 7, "]", line, source);
            offset = parse_integer(tokens[6], line, source);
            if (tokens[5] == "-") {
                if (offset < 0 || offset == std::numeric_limits<std::int64_t>::min()) {
                    fail(source, line.number, "invalid subtraction offset: " + tokens[6]);
                }
                offset = -offset;
            }
        }
        return make_instruction(opcode == "load" ? Opcode::Load : Opcode::Store, value_register,
                                address_register, 0, offset);
    }
    if (opcode == "add") {
        return assemble_three_registers(Opcode::Add, tokens, line, source, "add rd, ra, rb");
    }
    if (opcode == "sub") {
        return assemble_three_registers(Opcode::Sub, tokens, line, source, "sub rd, ra, rb");
    }
    if (opcode == "mul") {
        return assemble_three_registers(Opcode::Mul, tokens, line, source, "mul rd, ra, rb");
    }
    if (opcode == "div") {
        return assemble_three_registers(Opcode::Div, tokens, line, source, "div rd, ra, rb");
    }
    if (opcode == "mod") {
        return assemble_three_registers(Opcode::Mod, tokens, line, source, "mod rd, ra, rb");
    }
    if (opcode == "and") {
        return assemble_three_registers(Opcode::And, tokens, line, source, "and rd, ra, rb");
    }
    if (opcode == "or") {
        return assemble_three_registers(Opcode::Or, tokens, line, source, "or rd, ra, rb");
    }
    if (opcode == "xor") {
        return assemble_three_registers(Opcode::Xor, tokens, line, source, "xor rd, ra, rb");
    }
    if (opcode == "shl") {
        return assemble_three_registers(Opcode::Shl, tokens, line, source, "shl rd, value, count");
    }
    if (opcode == "shr") {
        return assemble_three_registers(Opcode::Shr, tokens, line, source, "shr rd, value, count");
    }
    if (opcode == "cmp") {
        return assemble_three_registers(Opcode::Cmp, tokens, line, source, "cmp rd, ra, rb");
    }
    if (opcode == "pixel") {
        return assemble_three_registers(Opcode::Pixel, tokens, line, source, "pixel x, y, color");
    }
    if (opcode == "jmp" || opcode == "call") {
        require_size(tokens, 2, line, source, opcode == "jmp" ? "jmp target" : "call target");
        return make_instruction(opcode == "jmp" ? Opcode::Jmp : Opcode::Call, 0, 0, 0,
                                resolve_target(tokens[1], labels, code_size, line, source));
    }
    if (opcode == "jz" || opcode == "jnz") {
        require_size(tokens, 4, line, source,
                     opcode == "jz" ? "jz register, target" : "jnz register, target");
        require_token(tokens, 2, ",", line, source);
        return make_instruction(opcode == "jz" ? Opcode::Jz : Opcode::Jnz,
                                parse_register(tokens[1], line, source), 0, 0,
                                resolve_target(tokens[3], labels, code_size, line, source));
    }
    if (opcode == "print" || opcode == "printc" || opcode == "push" || opcode == "pop") {
        require_size(tokens, 2, line, source,
                     opcode == "print"    ? "print register"
                     : opcode == "printc" ? "printc register"
                     : opcode == "push"   ? "push register"
                                          : "pop register");
        Opcode value = Opcode::Print;
        if (opcode == "printc")
            value = Opcode::PrintChar;
        if (opcode == "push")
            value = Opcode::Push;
        if (opcode == "pop")
            value = Opcode::Pop;
        return make_instruction(value, parse_register(tokens[1], line, source));
    }

    fail(source, line.number, "unknown opcode: " + tokens.front());
}

void append_data(const std::vector<std::string>& tokens, Program& program, const SourceLine& line,
                 std::string_view source) {
    if (tokens.size() < 2 || tokens.size() % 2 != 0) {
        fail(source, line.number, "expected: .data value[, value ...]");
    }
    for (std::size_t index = 1; index < tokens.size(); index += 2) {
        if (index > 1) {
            require_token(tokens, index - 1, ",", line, source);
        }
        if (program.data.size() == kRamCells) {
            fail(source, line.number, "data segment exceeds 4096 cells");
        }
        program.data.push_back(parse_integer(tokens[index], line, source));
    }
}

} // namespace

Program assemble(std::istream& input, std::string_view source_name) {
    std::vector<SourceLine> lines;
    std::string text;
    for (std::size_t line_number = 1; std::getline(input, text); ++line_number) {
        lines.push_back(SourceLine{line_number, text});
    }
    if (input.bad()) {
        throw AssembleError(std::string(source_name) + ": failed to read source");
    }

    std::unordered_map<std::string, Label> labels;
    std::uint32_t instruction_count = 0;
    std::string entry_token;
    std::size_t entry_line = 0;

    for (const SourceLine& line : lines) {
        auto [label, remainder] =
            split_label(line, trim(strip_comment(line, source_name)), source_name);
        if (!label.empty()) {
            const auto [found, inserted] =
                labels.emplace(label, Label{instruction_count, line.number});
            if (!inserted) {
                fail(source_name, line.number,
                     "duplicate label '" + label + "' (first defined on line " +
                         std::to_string(found->second.line) + ')');
            }
        }
        if (remainder.empty()) {
            continue;
        }

        const auto tokens = tokenize(line, remainder, source_name);
        if (tokens.front() == ".entry") {
            require_size(tokens, 2, line, source_name, ".entry label_or_address");
            if (!entry_token.empty()) {
                fail(source_name, line.number,
                     "duplicate .entry directive (first declared on line " +
                         std::to_string(entry_line) + ')');
            }
            entry_token = tokens[1];
            entry_line = line.number;
            continue;
        }
        if (tokens.front() == ".data") {
            continue;
        }
        if (tokens.front().starts_with('.')) {
            fail(source_name, line.number, "unknown directive: " + tokens.front());
        }
        if (instruction_count == kMaxCode) {
            fail(source_name, line.number, "program exceeds 65536 instructions");
        }
        ++instruction_count;
    }

    if (instruction_count == 0) {
        throw AssembleError(std::string(source_name) + ":1:1: program is empty");
    }

    Program program;
    program.code.reserve(instruction_count);
    for (const SourceLine& line : lines) {
        const auto [label, remainder] =
            split_label(line, trim(strip_comment(line, source_name)), source_name);
        (void)label;
        if (remainder.empty()) {
            continue;
        }
        const auto tokens = tokenize(line, remainder, source_name);
        if (tokens.front() == ".entry") {
            continue;
        }
        if (tokens.front() == ".data") {
            append_data(tokens, program, line, source_name);
            continue;
        }
        program.code.push_back(assemble_line(tokens, labels, instruction_count, line, source_name));
    }

    if (!entry_token.empty()) {
        const SourceLine line{entry_line, {}};
        program.entry = static_cast<std::uint32_t>(
            resolve_target(entry_token, labels, instruction_count, line, source_name));
    }

    try {
        validate_program(program);
    } catch (const FormatError& error) {
        throw AssembleError(std::string(source_name) + ": " + error.what());
    }
    return program;
}

} // namespace uvm
