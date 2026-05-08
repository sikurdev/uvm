#include "uvm_format.hpp"

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>

namespace {

using uvm::Instruction;
using uvm::Opcode;

struct Vm {
    std::array<std::int64_t, uvm::kRegisterCount> reg{};
    std::array<std::int64_t, uvm::kRamCells> ram{};
    std::array<Instruction, uvm::kMaxCode> code{};
    std::array<std::uint32_t, uvm::kFramebufferWidth * uvm::kFramebufferHeight> fb{};
    std::uint32_t code_count = 0;
    std::uint32_t ip = 0;
};

bool same_magic(const char magic[4]) {
    for (std::size_t i = 0; i < uvm::kMagic.size(); ++i) {
        if (magic[i] != uvm::kMagic[i]) {
            return false;
        }
    }
    return true;
}

bool read_exact(std::ifstream& in, char* dst, std::size_t bytes) {
    in.read(dst, static_cast<std::streamsize>(bytes));
    return in.good() || static_cast<std::size_t>(in.gcount()) == bytes;
}

bool load_program(const std::string& path, Vm& vm) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "uvm: cannot open " << path << "\n";
        return false;
    }

    uvm::FileHeader header{};
    if (!read_exact(in, reinterpret_cast<char*>(&header), sizeof(header))) {
        std::cerr << "uvm: truncated header\n";
        return false;
    }
    if (!same_magic(header.magic) || header.version != uvm::kVersion ||
        header.header_size != uvm::kHeaderSize) {
        std::cerr << "uvm: invalid file format\n";
        return false;
    }
    if (header.code_count > uvm::kMaxCode || header.data_count > uvm::kRamCells ||
        header.entry >= header.code_count) {
        std::cerr << "uvm: segment size or entry is out of range\n";
        return false;
    }

    const auto code_bytes = static_cast<std::size_t>(header.code_count) * sizeof(Instruction);
    if (!read_exact(in, reinterpret_cast<char*>(vm.code.data()), code_bytes)) {
        std::cerr << "uvm: truncated code segment\n";
        return false;
    }

    const auto data_bytes = static_cast<std::size_t>(header.data_count) * sizeof(std::int64_t);
    if (data_bytes != 0 &&
        !read_exact(in, reinterpret_cast<char*>(vm.ram.data()), data_bytes)) {
        std::cerr << "uvm: truncated data segment\n";
        return false;
    }

    vm.code_count = header.code_count;
    vm.ip = header.entry;
    return true;
}

bool save_bmp(const char* path, const Vm& vm) {
    constexpr std::uint32_t width = uvm::kFramebufferWidth;
    constexpr std::uint32_t height = uvm::kFramebufferHeight;
    constexpr std::uint32_t row_bytes = width * 4;
    constexpr std::uint32_t pixel_bytes = row_bytes * height;
    constexpr std::uint32_t file_bytes = 14 + 40 + pixel_bytes;

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }

    const unsigned char file_header[14] = {
        'B', 'M',
        static_cast<unsigned char>(file_bytes),
        static_cast<unsigned char>(file_bytes >> 8),
        static_cast<unsigned char>(file_bytes >> 16),
        static_cast<unsigned char>(file_bytes >> 24),
        0, 0, 0, 0,
        54, 0, 0, 0,
    };
    const unsigned char dib_header[40] = {
        40, 0, 0, 0,
        static_cast<unsigned char>(width),
        static_cast<unsigned char>(width >> 8),
        static_cast<unsigned char>(width >> 16),
        static_cast<unsigned char>(width >> 24),
        static_cast<unsigned char>(height),
        static_cast<unsigned char>(height >> 8),
        static_cast<unsigned char>(height >> 16),
        static_cast<unsigned char>(height >> 24),
        1, 0,
        32, 0,
        0, 0, 0, 0,
        static_cast<unsigned char>(pixel_bytes),
        static_cast<unsigned char>(pixel_bytes >> 8),
        static_cast<unsigned char>(pixel_bytes >> 16),
        static_cast<unsigned char>(pixel_bytes >> 24),
        0x13, 0x0B, 0, 0,
        0x13, 0x0B, 0, 0,
        0, 0, 0, 0,
        0, 0, 0, 0,
    };

    out.write(reinterpret_cast<const char*>(file_header), sizeof(file_header));
    out.write(reinterpret_cast<const char*>(dib_header), sizeof(dib_header));
    for (std::int32_t y = static_cast<std::int32_t>(height) - 1; y >= 0; --y) {
        const auto* row = &vm.fb[static_cast<std::size_t>(y) * width];
        out.write(reinterpret_cast<const char*>(row), row_bytes);
    }
    return static_cast<bool>(out);
}

int run(Vm& vm) {
    auto* const regs = vm.reg.data();
    auto* const ram = vm.ram.data();
    auto* const code = vm.code.data();
    auto* const fb = vm.fb.data();
    std::uint32_t ip = vm.ip;
    const std::uint32_t code_count = vm.code_count;

    for (;;) {
        if (ip >= code_count) {
            std::cerr << "uvm: ip out of range: " << ip << "\n";
            return 2;
        }

        const Instruction ins = code[ip++];

        switch (static_cast<Opcode>(ins.opcode)) {
            case Opcode::Nop:
                break;

            case Opcode::MovI:
                regs[ins.a] = ins.imm;
                break;

            case Opcode::Mov:
                regs[ins.a] = regs[ins.b];
                break;

            case Opcode::Load: {
                const auto addr = regs[ins.b] + ins.imm;
                if (addr < 0 || addr >= static_cast<std::int64_t>(uvm::kRamCells)) {
                    std::cerr << "uvm: LOAD address out of range\n";
                    return 3;
                }
                regs[ins.a] = ram[addr];
                break;
            }

            case Opcode::Store: {
                const auto addr = regs[ins.b] + ins.imm;
                if (addr < 0 || addr >= static_cast<std::int64_t>(uvm::kRamCells)) {
                    std::cerr << "uvm: STORE address out of range\n";
                    return 3;
                }
                ram[addr] = regs[ins.a];
                break;
            }

            case Opcode::Add:
                regs[ins.a] = regs[ins.b] + regs[ins.c];
                break;

            case Opcode::Sub:
                regs[ins.a] = regs[ins.b] - regs[ins.c];
                break;

            case Opcode::Cmp: {
                const auto lhs = regs[ins.b];
                const auto rhs = regs[ins.c];
                regs[ins.a] = (lhs > rhs) - (lhs < rhs);
                break;
            }

            case Opcode::Jmp:
                if (ins.imm < 0 || ins.imm >= code_count) {
                    std::cerr << "uvm: JMP target out of range\n";
                    return 4;
                }
                ip = static_cast<std::uint32_t>(ins.imm);
                break;

            case Opcode::Jz:
                if (regs[ins.a] == 0) {
                    if (ins.imm < 0 || ins.imm >= code_count) {
                        std::cerr << "uvm: JZ target out of range\n";
                        return 4;
                    }
                    ip = static_cast<std::uint32_t>(ins.imm);
                }
                break;

            case Opcode::Jnz:
                if (regs[ins.a] != 0) {
                    if (ins.imm < 0 || ins.imm >= code_count) {
                        std::cerr << "uvm: JNZ target out of range\n";
                        return 4;
                    }
                    ip = static_cast<std::uint32_t>(ins.imm);
                }
                break;

            case Opcode::Print:
                std::cout << regs[ins.a] << '\n';
                break;

            case Opcode::Halt:
                vm.ip = ip;
                return 0;

            case Opcode::Pixel: {
                const auto x = regs[ins.a];
                const auto y = regs[ins.b];
                if (x >= 0 && y >= 0 && x < uvm::kFramebufferWidth &&
                    y < uvm::kFramebufferHeight) {
                    fb[static_cast<std::size_t>(y) * uvm::kFramebufferWidth +
                       static_cast<std::size_t>(x)] =
                        static_cast<std::uint32_t>(regs[ins.c]);
                }
                break;
            }

            case Opcode::SaveBmp: {
                const auto addr = ins.imm;
                if (addr < 0 ||
                    addr + static_cast<std::int64_t>(uvm::kMaxBmpPath) >
                        static_cast<std::int64_t>(uvm::kRamCells * sizeof(std::int64_t))) {
                    std::cerr << "uvm: SAVEBMP path address out of range\n";
                    return 5;
                }
                const char* bytes = reinterpret_cast<const char*>(ram);
                if (!save_bmp(bytes + addr, vm)) {
                    std::cerr << "uvm: cannot save BMP: " << bytes + addr << "\n";
                    return 5;
                }
                break;
            }

            default:
                std::cerr << "uvm: illegal opcode " << static_cast<int>(ins.opcode) << "\n";
                return 6;
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: uvm <program.uvm>\n";
        return 1;
    }

    Vm vm;
    if (!load_program(argv[1], vm)) {
        return 1;
    }
    return run(vm);
}
