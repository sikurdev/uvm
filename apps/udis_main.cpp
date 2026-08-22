#include "uvm/disassembler.hpp"
#include "uvm/format.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

namespace {

void print_help() {
    std::cout << "Usage: udis <program.uvm>\n"
                 "\n"
                 "Validate and disassemble UVM bytecode.\n"
                 "\n"
                 "Options:\n"
                 "  --help     Show this help\n"
                 "  --version  Show the version\n";
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        print_help();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "udis " << uvm::kToolVersion << '\n';
        return 0;
    }
    if (argc != 2) {
        print_help();
        return 2;
    }

    const std::filesystem::path input_path = argv[1];
    std::ifstream input(input_path, std::ios::binary);
    if (!input) {
        std::cerr << "udis: cannot open bytecode: " << input_path.string() << '\n';
        return 3;
    }

    try {
        std::cout << uvm::disassemble(uvm::read_program(input));
        return 0;
    } catch (const uvm::FormatError& error) {
        std::cerr << "udis: invalid bytecode: " << error.what() << '\n';
        return 4;
    } catch (const std::exception& error) {
        std::cerr << "udis: " << error.what() << '\n';
        return 3;
    }
}
