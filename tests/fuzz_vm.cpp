#include "uvm/format.hpp"
#include "uvm/vm.hpp"

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size > 2'000'000) {
        return 0;
    }

    const std::string bytes(reinterpret_cast<const char*>(data), size);
    std::istringstream input(bytes, std::ios::in | std::ios::binary);
    try {
        uvm::Vm machine(uvm::read_program(input));
        std::ostringstream output;
        (void)machine.run(output, {.max_steps = 256});
    } catch (const uvm::FormatError&) {
    } catch (const uvm::RuntimeError&) {
    }
    return 0;
}
