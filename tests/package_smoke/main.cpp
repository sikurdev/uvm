#include <uvm/assembler.hpp>
#include <uvm/vm.hpp>

#include <sstream>

int main() {
    std::istringstream source("movi r0, 42\nprint r0\nhalt\n");
    uvm::Vm machine(uvm::assemble(source));
    std::ostringstream output;
    (void)machine.run(output);
    return output.str() == "42\n" ? 0 : 1;
}
