#include "uvm/format.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>

namespace uvm {
namespace {

[[noreturn]] void instruction_error(std::size_t index, const std::string& message) {
    throw FormatError("instruction " + std::to_string(index) + ": " + message);
}

void check_register(std::size_t index, std::uint8_t value, const char* operand) {
    if (value >= kRegisterCount) {
        instruction_error(index, std::string(operand) + " register r" + std::to_string(value) +
                                     " is out of range");
    }
}

void check_zero(std::size_t index, std::uint8_t value, const char* operand) {
    if (value != 0) {
        instruction_error(index, std::string("unused operand ") + operand + " must be zero");
    }
}

void check_zero(std::size_t index, std::int64_t value, const char* operand) {
    if (value != 0) {
        instruction_error(index, std::string("unused operand ") + operand + " must be zero");
    }
}

void check_target(std::size_t index, std::int64_t target, std::size_t code_size) {
    if (target < 0 || static_cast<std::uint64_t>(target) >= code_size) {
        instruction_error(index,
                          "control-flow target " + std::to_string(target) + " is out of range");
    }
}

std::uint8_t read_u8(std::istream& input) {
    char byte = 0;
    if (!input.get(byte)) {
        throw FormatError("truncated bytecode");
    }
    return static_cast<std::uint8_t>(static_cast<unsigned char>(byte));
}

std::uint16_t read_u16(std::istream& input) {
    std::uint16_t value = 0;
    for (unsigned shift = 0; shift < 16; shift += 8) {
        value |= static_cast<std::uint16_t>(read_u8(input)) << shift;
    }
    return value;
}

std::uint32_t read_u32(std::istream& input) {
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(read_u8(input)) << shift;
    }
    return value;
}

std::uint64_t read_u64(std::istream& input) {
    std::uint64_t value = 0;
    for (unsigned shift = 0; shift < 64; shift += 8) {
        value |= static_cast<std::uint64_t>(read_u8(input)) << shift;
    }
    return value;
}

void write_u8(std::ostream& output, std::uint8_t value) {
    output.put(std::bit_cast<char>(value));
}

void write_u16(std::ostream& output, std::uint16_t value) {
    for (unsigned shift = 0; shift < 16; shift += 8) {
        write_u8(output, static_cast<std::uint8_t>(value >> shift));
    }
}

void write_u32(std::ostream& output, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        write_u8(output, static_cast<std::uint8_t>(value >> shift));
    }
}

void write_u64(std::ostream& output, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        write_u8(output, static_cast<std::uint8_t>(value >> shift));
    }
}

} // namespace

bool is_known_opcode(std::uint8_t value) noexcept {
    switch (static_cast<Opcode>(value)) {
    case Opcode::Nop:
    case Opcode::MovI:
    case Opcode::Mov:
    case Opcode::Load:
    case Opcode::Store:
    case Opcode::Add:
    case Opcode::Sub:
    case Opcode::Cmp:
    case Opcode::Jmp:
    case Opcode::Jz:
    case Opcode::Jnz:
    case Opcode::Print:
    case Opcode::Halt:
    case Opcode::Pixel:
    case Opcode::Mul:
    case Opcode::Div:
    case Opcode::Mod:
    case Opcode::And:
    case Opcode::Or:
    case Opcode::Xor:
    case Opcode::Shl:
    case Opcode::Shr:
    case Opcode::PrintChar:
    case Opcode::Call:
    case Opcode::Ret:
    case Opcode::Push:
    case Opcode::Pop:
        return true;
    }
    return false;
}

std::string_view opcode_name(Opcode opcode) noexcept {
    switch (opcode) {
    case Opcode::Nop:
        return "NOP";
    case Opcode::MovI:
        return "MOVI";
    case Opcode::Mov:
        return "MOV";
    case Opcode::Load:
        return "LOAD";
    case Opcode::Store:
        return "STORE";
    case Opcode::Add:
        return "ADD";
    case Opcode::Sub:
        return "SUB";
    case Opcode::Cmp:
        return "CMP";
    case Opcode::Jmp:
        return "JMP";
    case Opcode::Jz:
        return "JZ";
    case Opcode::Jnz:
        return "JNZ";
    case Opcode::Print:
        return "PRINT";
    case Opcode::Halt:
        return "HALT";
    case Opcode::Pixel:
        return "PIXEL";
    case Opcode::Mul:
        return "MUL";
    case Opcode::Div:
        return "DIV";
    case Opcode::Mod:
        return "MOD";
    case Opcode::And:
        return "AND";
    case Opcode::Or:
        return "OR";
    case Opcode::Xor:
        return "XOR";
    case Opcode::Shl:
        return "SHL";
    case Opcode::Shr:
        return "SHR";
    case Opcode::PrintChar:
        return "PRINTC";
    case Opcode::Call:
        return "CALL";
    case Opcode::Ret:
        return "RET";
    case Opcode::Push:
        return "PUSH";
    case Opcode::Pop:
        return "POP";
    }
    return "UNKNOWN";
}

void validate_program(const Program& program) {
    if (program.code.empty()) {
        throw FormatError("code segment is empty");
    }
    if (program.code.size() > kMaxCode) {
        throw FormatError("code segment exceeds 65536 instructions");
    }
    if (program.data.size() > kRamCells) {
        throw FormatError("data segment exceeds 4096 cells");
    }
    if (program.entry >= program.code.size()) {
        throw FormatError("entry point is out of range");
    }

    for (std::size_t index = 0; index < program.code.size(); ++index) {
        const Instruction& instruction = program.code[index];
        if (!is_known_opcode(instruction.opcode)) {
            instruction_error(index, "unknown opcode " + std::to_string(instruction.opcode));
        }

        const auto opcode = static_cast<Opcode>(instruction.opcode);
        switch (opcode) {
        case Opcode::Nop:
        case Opcode::Halt:
        case Opcode::Ret:
            check_zero(index, instruction.a, "a");
            check_zero(index, instruction.b, "b");
            check_zero(index, instruction.c, "c");
            check_zero(index, instruction.immediate, "immediate");
            break;

        case Opcode::MovI:
            check_register(index, instruction.a, "destination");
            check_zero(index, instruction.b, "b");
            check_zero(index, instruction.c, "c");
            break;

        case Opcode::Mov:
            check_register(index, instruction.a, "destination");
            check_register(index, instruction.b, "source");
            check_zero(index, instruction.c, "c");
            check_zero(index, instruction.immediate, "immediate");
            break;

        case Opcode::Load:
        case Opcode::Store:
            check_register(index, instruction.a, opcode == Opcode::Load ? "destination" : "source");
            check_register(index, instruction.b, "address");
            check_zero(index, instruction.c, "c");
            break;

        case Opcode::Add:
        case Opcode::Sub:
        case Opcode::Cmp:
        case Opcode::Mul:
        case Opcode::Div:
        case Opcode::Mod:
        case Opcode::And:
        case Opcode::Or:
        case Opcode::Xor:
        case Opcode::Shl:
        case Opcode::Shr:
            check_register(index, instruction.a, "destination");
            check_register(index, instruction.b, "left source");
            check_register(index, instruction.c, "right source");
            check_zero(index, instruction.immediate, "immediate");
            break;

        case Opcode::Jmp:
        case Opcode::Call:
            check_zero(index, instruction.a, "a");
            check_zero(index, instruction.b, "b");
            check_zero(index, instruction.c, "c");
            check_target(index, instruction.immediate, program.code.size());
            break;

        case Opcode::Jz:
        case Opcode::Jnz:
            check_register(index, instruction.a, "condition");
            check_zero(index, instruction.b, "b");
            check_zero(index, instruction.c, "c");
            check_target(index, instruction.immediate, program.code.size());
            break;

        case Opcode::Print:
        case Opcode::PrintChar:
        case Opcode::Push:
        case Opcode::Pop:
            check_register(index, instruction.a, opcode == Opcode::Pop ? "destination" : "source");
            check_zero(index, instruction.b, "b");
            check_zero(index, instruction.c, "c");
            check_zero(index, instruction.immediate, "immediate");
            break;

        case Opcode::Pixel:
            check_register(index, instruction.a, "x");
            check_register(index, instruction.b, "y");
            check_register(index, instruction.c, "color");
            check_zero(index, instruction.immediate, "immediate");
            break;
        }
    }
}

Program read_program(std::istream& input) {
    for (std::uint8_t expected : kMagic) {
        if (read_u8(input) != expected) {
            throw FormatError("invalid magic, expected UVM1");
        }
    }

    const auto version = read_u16(input);
    const auto header_size = read_u16(input);
    Program program;
    program.entry = read_u32(input);
    const auto code_count = read_u32(input);
    const auto data_count = read_u32(input);
    const auto flags = read_u32(input);
    const auto reserved = read_u32(input);
    const auto reserved2 = read_u32(input);

    if (version != kFormatVersion) {
        throw FormatError("unsupported bytecode version " + std::to_string(version));
    }
    if (header_size != kHeaderSize) {
        throw FormatError("invalid header size " + std::to_string(header_size));
    }
    if (flags != 0 || reserved != 0 || reserved2 != 0) {
        throw FormatError("header flags and reserved fields must be zero");
    }
    if (code_count == 0 || code_count > kMaxCode) {
        throw FormatError("code count is out of range");
    }
    if (data_count > kRamCells) {
        throw FormatError("data count is out of range");
    }
    if (program.entry >= code_count) {
        throw FormatError("entry point is out of range");
    }

    program.code.reserve(code_count);
    for (std::uint32_t index = 0; index < code_count; ++index) {
        Instruction instruction;
        instruction.opcode = read_u8(input);
        instruction.a = read_u8(input);
        instruction.b = read_u8(input);
        instruction.c = read_u8(input);
        instruction.immediate = std::bit_cast<std::int64_t>(read_u64(input));
        if (read_u32(input) != 0) {
            instruction_error(index, "padding must be zero");
        }
        program.code.push_back(instruction);
    }

    program.data.reserve(data_count);
    for (std::uint32_t index = 0; index < data_count; ++index) {
        program.data.push_back(std::bit_cast<std::int64_t>(read_u64(input)));
    }

    char trailing = 0;
    if (input.get(trailing)) {
        throw FormatError("trailing bytes after data segment");
    }
    if (!input.eof()) {
        throw FormatError("failed while reading bytecode");
    }

    validate_program(program);
    return program;
}

void write_program(std::ostream& output, const Program& program) {
    validate_program(program);

    for (std::uint8_t byte : kMagic) {
        write_u8(output, byte);
    }
    write_u16(output, kFormatVersion);
    write_u16(output, kHeaderSize);
    write_u32(output, program.entry);
    write_u32(output, static_cast<std::uint32_t>(program.code.size()));
    write_u32(output, static_cast<std::uint32_t>(program.data.size()));
    write_u32(output, 0);
    write_u32(output, 0);
    write_u32(output, 0);

    for (const Instruction& instruction : program.code) {
        write_u8(output, instruction.opcode);
        write_u8(output, instruction.a);
        write_u8(output, instruction.b);
        write_u8(output, instruction.c);
        write_u64(output, std::bit_cast<std::uint64_t>(instruction.immediate));
        write_u32(output, 0);
    }
    for (std::int64_t cell : program.data) {
        write_u64(output, std::bit_cast<std::uint64_t>(cell));
    }

    if (!output) {
        throw FormatError("failed to write bytecode");
    }
}

} // namespace uvm
