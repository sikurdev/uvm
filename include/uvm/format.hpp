#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace uvm {

inline constexpr std::uint8_t kMagic[4] = {0x55, 0x56, 0x4D, 0x31};
inline constexpr std::uint16_t kFormatVersion = 1;
inline constexpr std::uint16_t kHeaderSize = 32;
inline constexpr std::uint32_t kInstructionSize = 16;
inline constexpr std::uint32_t kMaxCode = 65'536;
inline constexpr std::uint32_t kRamCells = 4'096;
inline constexpr std::uint32_t kRegisterCount = 16;
inline constexpr std::uint32_t kFramebufferWidth = 128;
inline constexpr std::uint32_t kFramebufferHeight = 128;
inline constexpr std::size_t kFramebufferPixels =
    static_cast<std::size_t>(kFramebufferWidth) * kFramebufferHeight;
inline constexpr std::uint32_t kStackDepth = 1'024;
inline constexpr std::uint32_t kCallStackDepth = 1'024;
inline constexpr std::string_view kToolVersion = "0.1.0";

enum class Opcode : std::uint8_t {
    Nop = 0x00,
    MovI = 0x01,
    Mov = 0x02,
    Load = 0x03,
    Store = 0x04,
    Add = 0x05,
    Sub = 0x06,
    Cmp = 0x07,
    Jmp = 0x08,
    Jz = 0x09,
    Jnz = 0x0A,
    Print = 0x0B,
    Halt = 0x0C,
    Pixel = 0x0D,
    // 0x0E was an unsafe guest-controlled file-write instruction in the prototype.
    Mul = 0x0F,
    Div = 0x10,
    Mod = 0x11,
    And = 0x12,
    Or = 0x13,
    Xor = 0x14,
    Shl = 0x15,
    Shr = 0x16,
    PrintChar = 0x17,
    Call = 0x18,
    Ret = 0x19,
    Push = 0x1A,
    Pop = 0x1B,
};

struct Instruction {
    std::uint8_t opcode = 0;
    std::uint8_t a = 0;
    std::uint8_t b = 0;
    std::uint8_t c = 0;
    std::int64_t immediate = 0;

    bool operator==(const Instruction&) const = default;
};

struct Program {
    std::uint32_t entry = 0;
    std::vector<Instruction> code;
    std::vector<std::int64_t> data;

    bool operator==(const Program&) const = default;
};

class FormatError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

[[nodiscard]] bool is_known_opcode(std::uint8_t value) noexcept;
[[nodiscard]] std::string_view opcode_name(Opcode opcode) noexcept;

// Decodes and validates the canonical little-endian UVM1 format.
[[nodiscard]] Program read_program(std::istream& input);

// Validates before writing the canonical little-endian UVM1 format.
void write_program(std::ostream& output, const Program& program);

// Verifies structural limits, operand registers, and static control-flow targets.
void validate_program(const Program& program);

} // namespace uvm
