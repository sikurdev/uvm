#pragma once

#include <array>
#include <cstdint>

namespace uvm {

constexpr std::array<char, 4> kMagic{'U', 'V', 'M', '1'};
constexpr std::uint16_t kVersion = 1;
constexpr std::uint16_t kHeaderSize = 32;
constexpr std::uint32_t kMaxCode = 65536;
constexpr std::uint32_t kRamCells = 4096;
constexpr std::uint32_t kRegisterCount = 16;
constexpr std::uint32_t kFramebufferWidth = 128;
constexpr std::uint32_t kFramebufferHeight = 128;
constexpr std::uint32_t kMaxBmpPath = 96;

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
    SaveBmp = 0x0E,
};

#pragma pack(push, 1)
struct FileHeader {
    char magic[4];
    std::uint16_t version;
    std::uint16_t header_size;
    std::uint32_t entry;
    std::uint32_t code_count;
    std::uint32_t data_count;
    std::uint32_t flags;
    std::uint32_t reserved;
    std::uint32_t reserved2;
};

struct Instruction {
    std::uint8_t opcode;
    std::uint8_t a;
    std::uint8_t b;
    std::uint8_t c;
    std::int64_t imm;
    std::uint32_t pad;
};
#pragma pack(pop)

static_assert(sizeof(FileHeader) == kHeaderSize);
static_assert(sizeof(Instruction) == 16);

}  // namespace uvm
