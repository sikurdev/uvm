#pragma once

#include "uvm/format.hpp"

#include <iosfwd>
#include <stdexcept>
#include <string_view>

namespace uvm {

class AssembleError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

[[nodiscard]] Program assemble(std::istream& input, std::string_view source_name = "<input>");

} // namespace uvm
