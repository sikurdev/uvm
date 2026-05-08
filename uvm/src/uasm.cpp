#include "uvm_format.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

using uvm::Instruction;
using uvm::Opcode;

std::string trim(std::string value) {
    auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::string lower(std::string value) {
    for (auto& ch : value) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return value;
}

std::vector<std::string> tokenize(std::string line) {
    const auto comment = line.find(';');
    if (comment != std::string::npos) {
        line.resize(comment);
    }

    std::vector<std::string> out;
    std::string token;
    bool in_string = false;

    for (char ch : line) {
        if (ch == '"') {
            token.push_back(ch);
            in_string = !in_string;
            continue;
        }
        if (!in_string && (std::isspace(static_cast<unsigned char>(ch)) || ch == ',' ||
                           ch == '[' || ch == ']' || ch == '+')) {
            if (!token.empty()) {
                out.push_back(token);
                token.clear();
            }
            continue;
        }
        token.push_back(ch);
    }
    if (!token.empty()) {
        out.push_back(token);
    }
    return out;
}

bool is_label_only(const std::string& line, std::string& label) {
    const auto stripped = trim(line.substr(0, line.find(';')));
    if (stripped.empty() || stripped.back() != ':') {
        return false;
    }
    label = stripped.substr(0, stripped.size() - 1);
    return !label.empty();
}

std::int64_t parse_i64(const std::string& token) {
    std::int64_t value = 0;
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    int base = 10;
    if (token.starts_with("0x") || token.starts_with("0X")) {
        begin += 2;
        base = 16;
    }
    const auto [ptr, ec] = std::from_chars(begin, end, value, base);
    if (ec != std::errc{} || ptr != end) {
        throw std::runtime_error("invalid integer: " + token);
    }
    return value;
}

std::uint8_t parse_reg(const std::string& token) {
    if (token.size() < 2 || (token[0] != 'r' && token[0] != 'R')) {
        throw std::runtime_error("expected register, got: " + token);
    }
    const auto id = parse_i64(token.substr(1));
    if (id < 0 || id >= uvm::kRegisterCount) {
        throw std::runtime_error("register out of range: " + token);
    }
    return static_cast<std::uint8_t>(id);
}

std::int64_t resolve_target(
    const std::string& token,
    const std::unordered_map<std::string, std::uint32_t>& labels) {
    const auto it = labels.find(token);
    if (it != labels.end()) {
        return it->second;
    }
    return parse_i64(token);
}

std::string unquote(const std::string& token) {
    if (token.size() < 2 || token.front() != '"' || token.back() != '"') {
        throw std::runtime_error("expected quoted string, got: " + token);
    }
    return token.substr(1, token.size() - 2);
}

Instruction ins(Opcode opcode, std::uint8_t a = 0, std::uint8_t b = 0, std::uint8_t c = 0,
                std::int64_t imm = 0) {
    return Instruction{static_cast<std::uint8_t>(opcode), a, b, c, imm, 0};
}

Instruction assemble_line(
    const std::vector<std::string>& t,
    const std::unordered_map<std::string, std::uint32_t>& labels,
    std::vector<std::int64_t>& data) {
    const auto op = lower(t.at(0));

    if (op == "nop") {
        if (t.size() != 1) throw std::runtime_error("nop takes no operands");
        return ins(Opcode::Nop);
    }
    if (op == "movi") {
        if (t.size() != 3) throw std::runtime_error("movi rd, imm");
        return ins(Opcode::MovI, parse_reg(t[1]), 0, 0, parse_i64(t[2]));
    }
    if (op == "mov") {
        if (t.size() != 3) throw std::runtime_error("mov rd, rs");
        return ins(Opcode::Mov, parse_reg(t[1]), parse_reg(t[2]));
    }
    if (op == "load") {
        if (t.size() != 4) throw std::runtime_error("load rd, [base + imm]");
        return ins(Opcode::Load, parse_reg(t[1]), parse_reg(t[2]), 0, parse_i64(t[3]));
    }
    if (op == "store") {
        if (t.size() != 4) throw std::runtime_error("store rs, [base + imm]");
        return ins(Opcode::Store, parse_reg(t[1]), parse_reg(t[2]), 0, parse_i64(t[3]));
    }
    if (op == "add") {
        if (t.size() != 4) throw std::runtime_error("add rd, ra, rb");
        return ins(Opcode::Add, parse_reg(t[1]), parse_reg(t[2]), parse_reg(t[3]));
    }
    if (op == "sub") {
        if (t.size() != 4) throw std::runtime_error("sub rd, ra, rb");
        return ins(Opcode::Sub, parse_reg(t[1]), parse_reg(t[2]), parse_reg(t[3]));
    }
    if (op == "cmp") {
        if (t.size() != 4) throw std::runtime_error("cmp rd, ra, rb");
        return ins(Opcode::Cmp, parse_reg(t[1]), parse_reg(t[2]), parse_reg(t[3]));
    }
    if (op == "jmp") {
        if (t.size() != 2) throw std::runtime_error("jmp label");
        return ins(Opcode::Jmp, 0, 0, 0, resolve_target(t[1], labels));
    }
    if (op == "jz") {
        if (t.size() != 3) throw std::runtime_error("jz r, label");
        return ins(Opcode::Jz, parse_reg(t[1]), 0, 0, resolve_target(t[2], labels));
    }
    if (op == "jnz") {
        if (t.size() != 3) throw std::runtime_error("jnz r, label");
        return ins(Opcode::Jnz, parse_reg(t[1]), 0, 0, resolve_target(t[2], labels));
    }
    if (op == "print") {
        if (t.size() != 2) throw std::runtime_error("print r");
        return ins(Opcode::Print, parse_reg(t[1]));
    }
    if (op == "halt") {
        if (t.size() != 1) throw std::runtime_error("halt takes no operands");
        return ins(Opcode::Halt);
    }
    if (op == "pixel") {
        if (t.size() != 4) throw std::runtime_error("pixel xreg, yreg, colorreg");
        return ins(Opcode::Pixel, parse_reg(t[1]), parse_reg(t[2]), parse_reg(t[3]));
    }
    if (op == "savebmp") {
        if (t.size() != 2) throw std::runtime_error("savebmp \"path.bmp\"");
        const auto path = unquote(t[1]);
        const auto byte_addr = static_cast<std::int64_t>(data.size() * sizeof(std::int64_t));
        std::array<char, uvm::kMaxBmpPath> bytes{};
        if (path.size() + 1 > bytes.size()) {
            throw std::runtime_error("BMP path too long");
        }
        std::copy(path.begin(), path.end(), bytes.begin());
        for (std::size_t i = 0; i < bytes.size(); i += sizeof(std::int64_t)) {
            std::int64_t cell = 0;
            std::memcpy(&cell, bytes.data() + i, sizeof(cell));
            data.push_back(cell);
        }
        return ins(Opcode::SaveBmp, 0, 0, 0, byte_addr);
    }

    throw std::runtime_error("unknown opcode: " + t[0]);
}

std::vector<std::string> read_lines(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot open input: " + path);
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(line);
    }
    return lines;
}

void write_binary(
    const std::string& path,
    const std::vector<Instruction>& code,
    const std::vector<std::int64_t>& data) {
    if (code.empty() || code.size() > uvm::kMaxCode || data.size() > uvm::kRamCells) {
        throw std::runtime_error("program segment exceeds UVM limits");
    }

    uvm::FileHeader header{};
    std::copy(uvm::kMagic.begin(), uvm::kMagic.end(), header.magic);
    header.version = uvm::kVersion;
    header.header_size = uvm::kHeaderSize;
    header.entry = 0;
    header.code_count = static_cast<std::uint32_t>(code.size());
    header.data_count = static_cast<std::uint32_t>(data.size());

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot open output: " + path);
    }
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(code.data()),
              static_cast<std::streamsize>(code.size() * sizeof(Instruction)));
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size() * sizeof(std::int64_t)));
    }
    if (!out) {
        throw std::runtime_error("failed to write output: " + path);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: uasm <input.uasm> <output.uvm>\n";
        return 1;
    }

    try {
        const auto lines = read_lines(argv[1]);
        std::unordered_map<std::string, std::uint32_t> labels;
        std::uint32_t pc = 0;

        for (const auto& line : lines) {
            std::string label;
            if (is_label_only(line, label)) {
                labels[label] = pc;
                continue;
            }
            if (!tokenize(line).empty()) {
                ++pc;
            }
        }

        std::vector<Instruction> code;
        std::vector<std::int64_t> data;
        code.reserve(pc);

        for (const auto& line : lines) {
            std::string label;
            if (is_label_only(line, label)) {
                continue;
            }
            const auto tokens = tokenize(line);
            if (tokens.empty()) {
                continue;
            }
            code.push_back(assemble_line(tokens, labels, data));
        }

        write_binary(argv[2], code, data);
        std::cout << "assembled " << code.size() << " instructions -> " << argv[2] << "\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "uasm: " << error.what() << "\n";
        return 2;
    }
}
