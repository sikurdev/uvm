#pragma once

#include "uvm/format.hpp"

#include <string>

namespace uvm {

[[nodiscard]] std::string disassemble(const Program& program);

} // namespace uvm
