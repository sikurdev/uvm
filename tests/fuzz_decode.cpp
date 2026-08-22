#include "uvm/format.hpp"

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string bytes(reinterpret_cast<const char*>(data), size);
    std::istringstream input(bytes, std::ios::in | std::ios::binary);
    try {
        (void)uvm::read_program(input);
    } catch (const uvm::FormatError&) {
    }
    return 0;
}
