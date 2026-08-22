#include "uvm/assembler.hpp"
#include "uvm/format.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

namespace {

void print_help() {
    std::cout << "Usage: uasm <input.uasm> <output.uvm>\n"
                 "\n"
                 "Assemble UVM source into validated, little-endian bytecode.\n"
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
        std::cout << "uasm " << uvm::kToolVersion << '\n';
        return 0;
    }
    if (argc != 3) {
        print_help();
        return 2;
    }

    const std::filesystem::path input_path = argv[1];
    const std::filesystem::path output_path = argv[2];
    std::ifstream input(input_path);
    if (!input) {
        std::cerr << "uasm: cannot open source: " << input_path.string() << '\n';
        return 3;
    }

    try {
        const auto program = uvm::assemble(input, input_path.string());
        std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
        if (!output) {
            std::cerr << "uasm: cannot open output: " << output_path.string() << '\n';
            return 3;
        }
        uvm::write_program(output, program);
        output.close();
        if (!output) {
            std::cerr << "uasm: failed to close output: " << output_path.string() << '\n';
            return 3;
        }
        std::cout << "assembled " << program.code.size() << " instructions, " << program.data.size()
                  << " data cells -> " << output_path.string() << '\n';
        return 0;
    } catch (const uvm::AssembleError& error) {
        std::cerr << "uasm: " << error.what() << '\n';
        return 4;
    } catch (const std::exception& error) {
        std::cerr << "uasm: " << error.what() << '\n';
        return 3;
    }
}
