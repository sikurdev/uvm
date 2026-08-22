#pragma once

#include "uvm/format.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <stdexcept>
#include <string>

namespace uvm {

struct RunOptions {
    std::uint64_t max_steps = 10'000'000;
};

struct RunResult {
    std::uint64_t steps = 0;
    std::uint32_t final_ip = 0;
};

class RuntimeError : public std::runtime_error {
  public:
    RuntimeError(std::uint32_t instruction_pointer, const std::string& message);

    [[nodiscard]] std::uint32_t instruction_pointer() const noexcept;

  private:
    std::uint32_t instruction_pointer_;
};

class Vm {
  public:
    explicit Vm(Program program);

    [[nodiscard]] RunResult run(std::ostream& output, RunOptions options = {});
    void save_framebuffer(const std::filesystem::path& path) const;

    [[nodiscard]] const std::array<std::int64_t, kRegisterCount>& registers() const noexcept;
    [[nodiscard]] const std::array<std::int64_t, kRamCells>& ram() const noexcept;
    [[nodiscard]] const std::array<std::uint32_t, kFramebufferPixels>& framebuffer() const noexcept;

  private:
    Program program_;
    std::array<std::int64_t, kRegisterCount> registers_{};
    std::array<std::int64_t, kRamCells> ram_{};
    std::array<std::uint32_t, kFramebufferPixels> framebuffer_{};
    std::array<std::int64_t, kStackDepth> stack_{};
    std::array<std::uint32_t, kCallStackDepth> call_stack_{};
    std::uint32_t ip_ = 0;
    std::uint32_t stack_size_ = 0;
    std::uint32_t call_stack_size_ = 0;
    bool halted_ = false;
    bool faulted_ = false;
};

} // namespace uvm
