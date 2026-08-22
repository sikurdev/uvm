#include "uvm/format.hpp"
#include "uvm/vm.hpp"

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr int kUsageError = 2;
constexpr int kIoError = 3;
constexpr int kBytecodeError = 4;
constexpr int kRuntimeError = 5;

void print_help() {
    std::cout << "Usage: uvm [options] <program.uvm>\n"
                 "\n"
                 "Execute validated UVM bytecode.\n"
                 "\n"
                 "Options:\n"
                 "  --max-steps N       Stop after N instructions (default: 10000000)\n"
                 "  --framebuffer PATH  Save the final 128x128 framebuffer as a BMP\n"
                 "  --help              Show this help\n"
                 "  --version           Show the version\n";
}

bool parse_step_count(std::string_view text, std::uint64_t& value) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size() && value != 0;
}

} // namespace

int main(int argc, char** argv) {
    uvm::RunOptions options;
    std::filesystem::path framebuffer_path;
    std::filesystem::path program_path;

    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--help") {
            print_help();
            return 0;
        }
        if (argument == "--version") {
            std::cout << "uvm " << uvm::kToolVersion << '\n';
            return 0;
        }
        if (argument == "--max-steps") {
            ++index;
            if (index == argc || !parse_step_count(argv[index], options.max_steps)) {
                std::cerr << "uvm: --max-steps requires a positive integer\n";
                return kUsageError;
            }
            continue;
        }
        if (argument.starts_with("--max-steps=")) {
            if (!parse_step_count(argument.substr(12), options.max_steps)) {
                std::cerr << "uvm: --max-steps requires a positive integer\n";
                return kUsageError;
            }
            continue;
        }
        if (argument == "--framebuffer") {
            ++index;
            if (index == argc) {
                std::cerr << "uvm: --framebuffer requires an output path\n";
                return kUsageError;
            }
            framebuffer_path = argv[index];
            continue;
        }
        if (!argument.empty() && argument.front() == '-') {
            std::cerr << "uvm: unknown option: " << argument << '\n';
            return kUsageError;
        }
        if (!program_path.empty()) {
            std::cerr << "uvm: expected exactly one bytecode file\n";
            return kUsageError;
        }
        program_path = argv[index];
    }

    if (program_path.empty()) {
        print_help();
        return kUsageError;
    }

    std::ifstream input(program_path, std::ios::binary);
    if (!input) {
        std::cerr << "uvm: cannot open bytecode: " << program_path.string() << '\n';
        return kIoError;
    }

    try {
        auto machine = std::make_unique<uvm::Vm>(uvm::read_program(input));
        (void)machine->run(std::cout, options);
        if (!framebuffer_path.empty()) {
            machine->save_framebuffer(framebuffer_path);
        }
        return 0;
    } catch (const uvm::FormatError& error) {
        std::cerr << "uvm: invalid bytecode: " << error.what() << '\n';
        return kBytecodeError;
    } catch (const uvm::RuntimeError& error) {
        std::cerr << "uvm: " << error.what() << '\n';
        return kRuntimeError;
    } catch (const std::exception& error) {
        std::cerr << "uvm: " << error.what() << '\n';
        return kIoError;
    }
}
