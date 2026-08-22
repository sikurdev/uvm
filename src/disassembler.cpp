#include "uvm/disassembler.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>

namespace uvm {
namespace {

std::string label_name(std::uint32_t address) {
    std::ostringstream output;
    output << 'L' << std::setfill('0') << std::setw(4) << address;
    return output.str();
}

std::string memory_operand(std::uint8_t base, std::int64_t offset) {
    std::ostringstream output;
    output << "[r" << static_cast<unsigned>(base);
    if (offset != 0) {
        output << " + " << offset;
    }
    output << ']';
    return output.str();
}

} // namespace

std::string disassemble(const Program& program) {
    validate_program(program);

    std::map<std::uint32_t, std::string> labels;
    labels.emplace(program.entry, label_name(program.entry));
    for (const Instruction& instruction : program.code) {
        const auto opcode = static_cast<Opcode>(instruction.opcode);
        if (opcode == Opcode::Jmp || opcode == Opcode::Jz || opcode == Opcode::Jnz ||
            opcode == Opcode::Call) {
            const auto target = static_cast<std::uint32_t>(instruction.immediate);
            labels.emplace(target, label_name(target));
        }
    }

    std::ostringstream output;
    output << "; UVM disassembly: " << program.code.size() << " instructions, "
           << program.data.size() << " data cells\n";
    output << ".entry " << labels.at(program.entry) << "\n\n";

    for (std::uint32_t index = 0; index < program.code.size(); ++index) {
        if (const auto label = labels.find(index); label != labels.end()) {
            output << label->second << ":\n";
        }

        const Instruction& instruction = program.code[index];
        const auto opcode = static_cast<Opcode>(instruction.opcode);
        output << "    ";
        switch (opcode) {
        case Opcode::Nop:
            output << "nop";
            break;
        case Opcode::MovI:
            output << "movi r" << static_cast<unsigned>(instruction.a) << ", "
                   << instruction.immediate;
            break;
        case Opcode::Mov:
            output << "mov r" << static_cast<unsigned>(instruction.a) << ", r"
                   << static_cast<unsigned>(instruction.b);
            break;
        case Opcode::Load:
            output << "load r" << static_cast<unsigned>(instruction.a) << ", "
                   << memory_operand(instruction.b, instruction.immediate);
            break;
        case Opcode::Store:
            output << "store r" << static_cast<unsigned>(instruction.a) << ", "
                   << memory_operand(instruction.b, instruction.immediate);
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
        case Opcode::Pixel: {
            std::string name(opcode_name(opcode));
            for (char& character : name) {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }
            output << name << " r" << static_cast<unsigned>(instruction.a) << ", r"
                   << static_cast<unsigned>(instruction.b) << ", r"
                   << static_cast<unsigned>(instruction.c);
            break;
        }
        case Opcode::Jmp:
        case Opcode::Call: {
            std::string name(opcode_name(opcode));
            for (char& character : name) {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }
            output << name << ' ' << labels.at(static_cast<std::uint32_t>(instruction.immediate));
            break;
        }
        case Opcode::Jz:
        case Opcode::Jnz: {
            std::string name(opcode_name(opcode));
            for (char& character : name) {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }
            output << name << " r" << static_cast<unsigned>(instruction.a) << ", "
                   << labels.at(static_cast<std::uint32_t>(instruction.immediate));
            break;
        }
        case Opcode::Print:
            output << "print r" << static_cast<unsigned>(instruction.a);
            break;
        case Opcode::PrintChar:
            output << "printc r" << static_cast<unsigned>(instruction.a);
            break;
        case Opcode::Push:
            output << "push r" << static_cast<unsigned>(instruction.a);
            break;
        case Opcode::Pop:
            output << "pop r" << static_cast<unsigned>(instruction.a);
            break;
        case Opcode::Ret:
            output << "ret";
            break;
        case Opcode::Halt:
            output << "halt";
            break;
        }
        output << '\n';
    }

    if (!program.data.empty()) {
        output << "\n; Initial RAM cells\n";
        for (std::size_t index = 0; index < program.data.size(); index += 8) {
            output << ".data ";
            const auto end = std::min(program.data.size(), index + 8);
            for (std::size_t cell = index; cell < end; ++cell) {
                if (cell != index)
                    output << ", ";
                output << program.data[cell];
            }
            output << '\n';
        }
    }
    return output.str();
}

} // namespace uvm
