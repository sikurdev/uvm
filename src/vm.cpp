#include "uvm/vm.hpp"

#include <bit>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <ostream>
#include <string>
#include <utility>

namespace uvm {
namespace {

std::int64_t wrap_add(std::int64_t left, std::int64_t right) noexcept {
    const auto result = std::bit_cast<std::uint64_t>(left) + std::bit_cast<std::uint64_t>(right);
    return std::bit_cast<std::int64_t>(result);
}

std::int64_t wrap_subtract(std::int64_t left, std::int64_t right) noexcept {
    const auto result = std::bit_cast<std::uint64_t>(left) - std::bit_cast<std::uint64_t>(right);
    return std::bit_cast<std::int64_t>(result);
}

std::int64_t wrap_multiply(std::int64_t left, std::int64_t right) noexcept {
    const auto result = std::bit_cast<std::uint64_t>(left) * std::bit_cast<std::uint64_t>(right);
    return std::bit_cast<std::int64_t>(result);
}

std::uint32_t checked_address(std::int64_t base, std::int64_t offset,
                              std::uint32_t instruction_pointer) {
    if ((offset > 0 && base > std::numeric_limits<std::int64_t>::max() - offset) ||
        (offset < 0 && base < std::numeric_limits<std::int64_t>::min() - offset)) {
        throw RuntimeError(instruction_pointer, "effective address overflow");
    }
    const auto address = base + offset;
    if (address < 0 || address >= static_cast<std::int64_t>(kRamCells)) {
        throw RuntimeError(instruction_pointer,
                           "RAM address " + std::to_string(address) + " is out of range");
    }
    return static_cast<std::uint32_t>(address);
}

void write_u16(std::ostream& output, std::uint16_t value) {
    output.put(std::bit_cast<char>(static_cast<std::uint8_t>(value)));
    output.put(std::bit_cast<char>(static_cast<std::uint8_t>(value >> 8)));
}

void write_u32(std::ostream& output, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        output.put(std::bit_cast<char>(static_cast<std::uint8_t>(value >> shift)));
    }
}

} // namespace

RuntimeError::RuntimeError(std::uint32_t instruction_pointer, const std::string& message)
    : std::runtime_error("runtime fault at ip " + std::to_string(instruction_pointer) + ": " +
                         message),
      instruction_pointer_(instruction_pointer) {}

std::uint32_t RuntimeError::instruction_pointer() const noexcept {
    return instruction_pointer_;
}

Vm::Vm(Program program) : program_(std::move(program)) {
    validate_program(program_);
    for (std::size_t index = 0; index < program_.data.size(); ++index) {
        ram_[index] = program_.data[index];
    }
    ip_ = program_.entry;
}

RunResult Vm::run(std::ostream& output, RunOptions options) {
    if (options.max_steps == 0) {
        throw RuntimeError(ip_, "max_steps must be greater than zero");
    }
    if (faulted_) {
        throw RuntimeError(ip_, "VM is faulted");
    }
    if (halted_) {
        return RunResult{0, ip_};
    }

    std::uint64_t steps = 0;
    try {
        while (!halted_) {
            if (steps == options.max_steps) {
                throw RuntimeError(ip_, "instruction limit exceeded");
            }
            if (ip_ >= program_.code.size()) {
                throw RuntimeError(ip_, "instruction pointer is out of range");
            }

            const std::uint32_t instruction_pointer = ip_;
            const Instruction instruction = program_.code[ip_++];
            ++steps;

            switch (static_cast<Opcode>(instruction.opcode)) {
            case Opcode::Nop:
                break;

            case Opcode::MovI:
                registers_[instruction.a] = instruction.immediate;
                break;

            case Opcode::Mov:
                registers_[instruction.a] = registers_[instruction.b];
                break;

            case Opcode::Load: {
                const auto address = checked_address(registers_[instruction.b],
                                                     instruction.immediate, instruction_pointer);
                registers_[instruction.a] = ram_[address];
                break;
            }

            case Opcode::Store: {
                const auto address = checked_address(registers_[instruction.b],
                                                     instruction.immediate, instruction_pointer);
                ram_[address] = registers_[instruction.a];
                break;
            }

            case Opcode::Add:
                registers_[instruction.a] =
                    wrap_add(registers_[instruction.b], registers_[instruction.c]);
                break;

            case Opcode::Sub:
                registers_[instruction.a] =
                    wrap_subtract(registers_[instruction.b], registers_[instruction.c]);
                break;

            case Opcode::Mul:
                registers_[instruction.a] =
                    wrap_multiply(registers_[instruction.b], registers_[instruction.c]);
                break;

            case Opcode::Div: {
                const auto left = registers_[instruction.b];
                const auto right = registers_[instruction.c];
                if (right == 0) {
                    throw RuntimeError(instruction_pointer, "division by zero");
                }
                if (left == std::numeric_limits<std::int64_t>::min() && right == -1) {
                    registers_[instruction.a] = left;
                } else {
                    registers_[instruction.a] = left / right;
                }
                break;
            }

            case Opcode::Mod: {
                const auto left = registers_[instruction.b];
                const auto right = registers_[instruction.c];
                if (right == 0) {
                    throw RuntimeError(instruction_pointer, "remainder by zero");
                }
                if (left == std::numeric_limits<std::int64_t>::min() && right == -1) {
                    registers_[instruction.a] = 0;
                } else {
                    registers_[instruction.a] = left % right;
                }
                break;
            }

            case Opcode::And: {
                const auto result = std::bit_cast<std::uint64_t>(registers_[instruction.b]) &
                                    std::bit_cast<std::uint64_t>(registers_[instruction.c]);
                registers_[instruction.a] = std::bit_cast<std::int64_t>(result);
                break;
            }

            case Opcode::Or: {
                const auto result = std::bit_cast<std::uint64_t>(registers_[instruction.b]) |
                                    std::bit_cast<std::uint64_t>(registers_[instruction.c]);
                registers_[instruction.a] = std::bit_cast<std::int64_t>(result);
                break;
            }

            case Opcode::Xor: {
                const auto result = std::bit_cast<std::uint64_t>(registers_[instruction.b]) ^
                                    std::bit_cast<std::uint64_t>(registers_[instruction.c]);
                registers_[instruction.a] = std::bit_cast<std::int64_t>(result);
                break;
            }

            case Opcode::Shl: {
                const auto shift = static_cast<unsigned>(
                    std::bit_cast<std::uint64_t>(registers_[instruction.c]) & 63U);
                const auto result = std::bit_cast<std::uint64_t>(registers_[instruction.b])
                                    << shift;
                registers_[instruction.a] = std::bit_cast<std::int64_t>(result);
                break;
            }

            case Opcode::Shr: {
                const auto shift = static_cast<unsigned>(
                    std::bit_cast<std::uint64_t>(registers_[instruction.c]) & 63U);
                const auto result =
                    std::bit_cast<std::uint64_t>(registers_[instruction.b]) >> shift;
                registers_[instruction.a] = std::bit_cast<std::int64_t>(result);
                break;
            }

            case Opcode::Cmp: {
                const auto left = registers_[instruction.b];
                const auto right = registers_[instruction.c];
                registers_[instruction.a] = (left > right) - (left < right);
                break;
            }

            case Opcode::Jmp:
                ip_ = static_cast<std::uint32_t>(instruction.immediate);
                break;

            case Opcode::Jz:
                if (registers_[instruction.a] == 0) {
                    ip_ = static_cast<std::uint32_t>(instruction.immediate);
                }
                break;

            case Opcode::Jnz:
                if (registers_[instruction.a] != 0) {
                    ip_ = static_cast<std::uint32_t>(instruction.immediate);
                }
                break;

            case Opcode::Call:
                if (call_stack_size_ == kCallStackDepth) {
                    throw RuntimeError(instruction_pointer, "call stack overflow");
                }
                call_stack_[call_stack_size_++] = ip_;
                ip_ = static_cast<std::uint32_t>(instruction.immediate);
                break;

            case Opcode::Ret:
                if (call_stack_size_ == 0) {
                    throw RuntimeError(instruction_pointer, "call stack underflow");
                }
                ip_ = call_stack_[--call_stack_size_];
                break;

            case Opcode::Push:
                if (stack_size_ == kStackDepth) {
                    throw RuntimeError(instruction_pointer, "data stack overflow");
                }
                stack_[stack_size_++] = registers_[instruction.a];
                break;

            case Opcode::Pop:
                if (stack_size_ == 0) {
                    throw RuntimeError(instruction_pointer, "data stack underflow");
                }
                registers_[instruction.a] = stack_[--stack_size_];
                break;

            case Opcode::Print: {
                char buffer[32]{};
                const auto [end, error] =
                    std::to_chars(buffer, buffer + sizeof(buffer), registers_[instruction.a]);
                if (error != std::errc{}) {
                    throw RuntimeError(instruction_pointer, "failed to format output");
                }
                try {
                    output.write(buffer, end - buffer);
                    output.put('\n');
                } catch (...) {
                    throw RuntimeError(instruction_pointer, "failed to write output");
                }
                if (!output) {
                    throw RuntimeError(instruction_pointer, "failed to write output");
                }
                break;
            }

            case Opcode::PrintChar:
                try {
                    output.put(std::bit_cast<char>(static_cast<std::uint8_t>(
                        std::bit_cast<std::uint64_t>(registers_[instruction.a]) & 0xFFU)));
                } catch (...) {
                    throw RuntimeError(instruction_pointer, "failed to write output");
                }
                if (!output) {
                    throw RuntimeError(instruction_pointer, "failed to write output");
                }
                break;

            case Opcode::Pixel: {
                const auto x = registers_[instruction.a];
                const auto y = registers_[instruction.b];
                if (x >= 0 && y >= 0 && x < static_cast<std::int64_t>(kFramebufferWidth) &&
                    y < static_cast<std::int64_t>(kFramebufferHeight)) {
                    framebuffer_[static_cast<std::size_t>(y) * kFramebufferWidth +
                                 static_cast<std::size_t>(x)] =
                        static_cast<std::uint32_t>(registers_[instruction.c]);
                }
                break;
            }

            case Opcode::Halt:
                halted_ = true;
                break;
            }
        }
    } catch (const RuntimeError& error) {
        ip_ = error.instruction_pointer();
        faulted_ = true;
        throw;
    }

    return RunResult{steps, ip_};
}

void Vm::save_framebuffer(const std::filesystem::path& path) const {
    constexpr std::uint32_t row_bytes = kFramebufferWidth * 4;
    constexpr std::uint32_t pixel_bytes = row_bytes * kFramebufferHeight;
    constexpr std::uint32_t file_bytes = 14 + 40 + pixel_bytes;

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("cannot open framebuffer output: " + path.string());
    }

    output.put(std::bit_cast<char>(std::uint8_t{0x42}));
    output.put(std::bit_cast<char>(std::uint8_t{0x4D}));
    write_u32(output, file_bytes);
    write_u16(output, 0);
    write_u16(output, 0);
    write_u32(output, 54);

    write_u32(output, 40);
    write_u32(output, kFramebufferWidth);
    write_u32(output, std::bit_cast<std::uint32_t>(-static_cast<std::int32_t>(kFramebufferHeight)));
    write_u16(output, 1);
    write_u16(output, 32);
    write_u32(output, 0);
    write_u32(output, pixel_bytes);
    write_u32(output, 2'835);
    write_u32(output, 2'835);
    write_u32(output, 0);
    write_u32(output, 0);

    for (std::uint32_t pixel : framebuffer_) {
        write_u32(output, pixel);
    }
    output.close();
    if (!output) {
        throw std::runtime_error("failed to write framebuffer output: " + path.string());
    }
}

const std::array<std::int64_t, kRegisterCount>& Vm::registers() const noexcept {
    return registers_;
}

const std::array<std::int64_t, kRamCells>& Vm::ram() const noexcept {
    return ram_;
}

const std::array<std::uint32_t, kFramebufferPixels>& Vm::framebuffer() const noexcept {
    return framebuffer_;
}

} // namespace uvm
