#include "uvm/assembler.hpp"
#include "uvm/disassembler.hpp"
#include "uvm/format.hpp"
#include "uvm/vm.hpp"

#include <bit>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

class TestFailure : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw TestFailure(message);
    }
}

template <typename Exception, typename Function>
void require_throws(Function&& function, std::string_view expected_message) {
    try {
        function();
    } catch (const Exception& error) {
        if (std::string_view(error.what()).find(expected_message) == std::string_view::npos) {
            throw TestFailure("exception message '" + std::string(error.what()) +
                              "' does not contain '" + std::string(expected_message) + "'");
        }
        return;
    } catch (const std::exception& error) {
        throw TestFailure("unexpected exception type: " + std::string(error.what()));
    }
    throw TestFailure("expected exception was not thrown");
}

uvm::Program assemble_source(std::string_view source) {
    std::istringstream input{std::string(source)};
    return uvm::assemble(input, "test.uasm");
}

std::string execute(uvm::Program program, std::uint64_t max_steps = 10'000) {
    uvm::Vm vm(std::move(program));
    std::ostringstream output;
    (void)vm.run(output, uvm::RunOptions{max_steps});
    return output.str();
}

std::string encode(const uvm::Program& program) {
    std::ostringstream output(std::ios::out | std::ios::binary);
    uvm::write_program(output, program);
    return output.str();
}

uvm::Program decode(const std::string& bytes) {
    std::istringstream input(bytes, std::ios::in | std::ios::binary);
    return uvm::read_program(input);
}

void store_u32(std::string& bytes, std::size_t offset, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.at(offset + shift / 8) =
            std::bit_cast<char>(static_cast<std::uint8_t>(value >> shift));
    }
}

void overwrite_instruction(std::string& bytes, std::size_t index, uvm::Opcode opcode,
                           std::uint8_t a, std::uint8_t b, std::uint8_t c, std::int64_t immediate) {
    const auto offset = static_cast<std::size_t>(uvm::kHeaderSize) +
                        index * static_cast<std::size_t>(uvm::kInstructionSize);
    bytes.at(offset) = std::bit_cast<char>(static_cast<std::uint8_t>(opcode));
    bytes.at(offset + 1) = std::bit_cast<char>(a);
    bytes.at(offset + 2) = std::bit_cast<char>(b);
    bytes.at(offset + 3) = std::bit_cast<char>(c);
    const auto encoded_immediate = std::bit_cast<std::uint64_t>(immediate);
    for (unsigned shift = 0; shift < 64; shift += 8) {
        bytes.at(offset + 4 + shift / 8) =
            std::bit_cast<char>(static_cast<std::uint8_t>(encoded_immediate >> shift));
    }
    store_u32(bytes, offset + 12, 0);
}

void test_format_golden_and_round_trip() {
    uvm::Program program;
    program.code = {
        {static_cast<std::uint8_t>(uvm::Opcode::MovI), 2, 0, 0, -2},
        {static_cast<std::uint8_t>(uvm::Opcode::Halt), 0, 0, 0, 0},
    };
    program.data = {-1};

    const auto bytes = encode(program);
    const std::vector<unsigned char> expected = {
        0x55, 0x56, 0x4D, 0x31, 0x01, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00,
        0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
        0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    };
    const std::vector<unsigned char> actual(bytes.begin(), bytes.end());
    require(actual == expected, "encoded bytecode does not match the UVM1 golden bytes");
    require(decode(bytes) == program, "encode/decode round trip changed the program");
}

void test_malformed_bytecode_is_rejected() {
    uvm::Program program;
    program.code = {
        {static_cast<std::uint8_t>(uvm::Opcode::MovI), 2, 0, 0, -2},
        {static_cast<std::uint8_t>(uvm::Opcode::Halt), 0, 0, 0, 0},
    };
    const auto valid = encode(program);

    auto bad = valid;
    bad[0] = std::bit_cast<char>(std::uint8_t{0});
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "invalid magic");

    bad = valid;
    bad[4] = 2;
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "unsupported bytecode version");

    bad = valid;
    bad[6] = 31;
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "invalid header size");

    bad = valid;
    bad[20] = 1;
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "reserved fields");

    bad = valid;
    bad[32] = static_cast<char>(0xFF);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "unknown opcode");

    bad = valid;
    bad[33] = 16;
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "out of range");

    bad = valid;
    overwrite_instruction(bad, 0, uvm::Opcode::Add, 0, 16, 0, 0);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "out of range");

    bad = valid;
    overwrite_instruction(bad, 0, uvm::Opcode::Add, 0, 0, 16, 0);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "out of range");

    bad = valid;
    overwrite_instruction(bad, 0, uvm::Opcode::Halt, 0, 1, 0, 0);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "unused operand b");

    bad = valid;
    bad[44] = 1;
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "padding must be zero");

    bad = valid;
    overwrite_instruction(bad, 0, uvm::Opcode::Jmp, 0, 0, 0, 2);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "target 2 is out of range");

    for (const auto opcode : {uvm::Opcode::Jz, uvm::Opcode::Jnz}) {
        bad = valid;
        overwrite_instruction(bad, 0, opcode, 0, 0, 0, 2);
        require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "target 2 is out of range");
    }

    bad = valid;
    overwrite_instruction(bad, 0, uvm::Opcode::Call, 0, 0, 0, 2);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "target 2 is out of range");

    bad = valid;
    store_u32(bad, 12, 0);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "code count is out of range");

    bad = valid;
    store_u32(bad, 12, uvm::kMaxCode + 1);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "code count is out of range");

    bad = valid;
    store_u32(bad, 16, uvm::kRamCells + 1);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "data count is out of range");

    bad = valid;
    store_u32(bad, 8, 2);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "entry point is out of range");

    bad = valid;
    bad.push_back('\0');
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "trailing bytes");

    bad = valid.substr(0, valid.size() - 1);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "truncated bytecode");

    bad = valid.substr(0, uvm::kHeaderSize - 1);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "truncated bytecode");

    bad = valid.substr(0, uvm::kHeaderSize + uvm::kInstructionSize - 1);
    require_throws<uvm::FormatError>([&] { (void)decode(bad); }, "truncated bytecode");

    uvm::Program unreachable = program;
    unreachable.code[0] = {static_cast<std::uint8_t>(uvm::Opcode::Halt), 0, 0, 0, 0};
    unreachable.code[1] = {static_cast<std::uint8_t>(uvm::Opcode::MovI), 16, 0, 0, 0};
    require_throws<uvm::FormatError>([&] { uvm::validate_program(unreachable); }, "out of range");
}

void test_assembler_and_disassembler() {
    const auto program = assemble_source(R"(
        ; labels may share a line with instructions
        .entry start
        start: movi r0, -0x10
        movi R1, 'A'
        store r1, [r2 + 3]
        load r3, [r2 - 4]
        printc r1
        halt
        .data 1, -2, 0x7f, ';', ' '
    )");
    require(program.entry == 0, "entry directive was not resolved");
    require(program.code.size() == 6, "assembler instruction count is wrong");
    require(program.code[0].immediate == -16, "negative hexadecimal parsing failed");
    require(program.code[1].immediate == 65, "character literal parsing failed");
    require(program.code[2].immediate == 3, "positive memory offset parsing failed");
    require(program.code[3].immediate == -4, "negative memory offset parsing failed");
    require(program.data == std::vector<std::int64_t>({1, -2, 127, 59, 32}),
            ".data parsing failed");

    const auto text = uvm::disassemble(program);
    const auto round_trip = assemble_source(text);
    require(round_trip == program, "disassembly did not reassemble to the same program");

    require_throws<uvm::AssembleError>([] { (void)assemble_source("x:\nx:\n halt\n"); },
                                       "duplicate label");
    require_throws<uvm::AssembleError>([] { (void)assemble_source("jmp missing\nhalt\n"); },
                                       "undefined label");
    require_throws<uvm::AssembleError>([] { (void)assemble_source("movi r16, 1\nhalt\n"); },
                                       "register out of range");
    require_throws<uvm::AssembleError>([] { (void)assemble_source("load r0, r1, 0\nhalt\n"); },
                                       "expected '['");
    require_throws<uvm::AssembleError>([] { (void)assemble_source(".entry 9\nhalt\n"); },
                                       "target out of range");
    require_throws<uvm::AssembleError>(
        [] { (void)assemble_source("movi r0, 9223372036854775808\nhalt\n"); },
        "overflowing integer");
}

void test_fibonacci() {
    const auto program = assemble_source(R"(
        .entry start
        start:
            movi r0, 20
            movi r1, 0
            movi r2, 0
            movi r3, 1
            movi r4, 1
        loop:
            cmp r5, r1, r0
            jz r5, done
            add r6, r2, r3
            mov r2, r3
            mov r3, r6
            add r1, r1, r4
            jmp loop
        done:
            print r2
            halt
    )");
    require(execute(program) == "6765\n", "Fibonacci program returned the wrong result");
}

void test_arithmetic_and_bitwise_isa() {
    const auto program = assemble_source(R"(
        movi r0, 7
        movi r1, 3
        add r2, r0, r1
        sub r3, r0, r1
        mul r4, r0, r1
        div r5, r0, r1
        mod r6, r0, r1
        and r7, r0, r1
        or r8, r0, r1
        xor r9, r0, r1
        shl r10, r0, r1
        shr r11, r0, r1
        cmp r12, r0, r1
        print r2
        movi r13, 'A'
        printc r13
        halt
    )");
    uvm::Vm vm(program);
    std::ostringstream output;
    output << std::hex << std::showpos;
    (void)vm.run(output);
    const auto& registers = vm.registers();
    require(registers[2] == 10 && registers[3] == 4 && registers[4] == 21,
            "basic arithmetic failed");
    require(registers[5] == 2 && registers[6] == 1, "division or remainder failed");
    require(registers[7] == 3 && registers[8] == 7 && registers[9] == 4,
            "bitwise operation failed");
    require(registers[10] == 56 && registers[11] == 0, "shift operation failed");
    require(registers[12] == 1, "CMP result is wrong");
    require(output.str() == "10\nA", "PRINT or PRINTC output is wrong");
}

void test_wrapping_arithmetic() {
    const auto program = assemble_source(R"(
        movi r0, 9223372036854775807
        movi r1, 1
        add r2, r0, r1
        sub r3, r2, r1
        movi r4, -9223372036854775808
        movi r5, -1
        div r6, r4, r5
        mod r7, r4, r5
        halt
    )");
    uvm::Vm vm(program);
    std::ostringstream output;
    (void)vm.run(output);
    const auto& registers = vm.registers();
    require(registers[2] == std::numeric_limits<std::int64_t>::min(),
            "ADD did not wrap modulo 2^64");
    require(registers[3] == std::numeric_limits<std::int64_t>::max(),
            "SUB did not wrap modulo 2^64");
    require(registers[6] == std::numeric_limits<std::int64_t>::min(),
            "INT64_MIN / -1 semantics are wrong");
    require(registers[7] == 0, "INT64_MIN % -1 semantics are wrong");

    const auto multiply = assemble_source(R"(
        movi r0, 9223372036854775807
        movi r1, 2
        mul r2, r0, r1
        halt
    )");
    uvm::Vm multiply_vm(multiply);
    (void)multiply_vm.run(output);
    require(multiply_vm.registers()[2] == -2, "MUL did not wrap modulo 2^64");
}

void test_memory_and_checked_addresses() {
    const auto program = assemble_source(R"(
        movi r0, 0
        movi r1, 42
        store r1, [r0]
        load r2, [r0]
        movi r0, 4095
        store r1, [r0]
        load r3, [r0]
        halt
    )");
    uvm::Vm vm(program);
    std::ostringstream output;
    (void)vm.run(output);
    require(vm.registers()[2] == 42 && vm.registers()[3] == 42,
            "LOAD/STORE failed at RAM boundaries");

    auto overflow = assemble_source(R"(
        movi r0, 9223372036854775807
        load r1, [r0 + 1]
        halt
    )");
    uvm::Vm overflow_vm(std::move(overflow));
    require_throws<uvm::RuntimeError>([&] { (void)overflow_vm.run(output); },
                                      "effective address overflow");
    require_throws<uvm::RuntimeError>([&] { (void)overflow_vm.run(output); }, "VM is faulted");

    auto out_of_range = assemble_source(R"(
        movi r0, -1
        load r1, [r0]
        halt
    )");
    uvm::Vm range_vm(std::move(out_of_range));
    require_throws<uvm::RuntimeError>([&] { (void)range_vm.run(output); },
                                      "RAM address -1 is out of range");
}

void test_control_flow_and_stacks() {
    const auto program = assemble_source(R"(
        movi r15, 99
        .entry start
        start: nop
        movi r0, 0
        jz r0, zero
        movi r1, 99
        zero: movi r1, 5
        jnz r1, nonzero
        movi r1, 99
        nonzero:
        push r1
        movi r1, 0
        pop r2
        call twice
        jmp done
        twice: add r3, r2, r2
        ret
        done: halt
    )");
    uvm::Vm vm(program);
    std::ostringstream output;
    (void)vm.run(output);
    require(vm.registers()[15] == 0, "entry point was ignored");
    require(vm.registers()[2] == 5 && vm.registers()[3] == 10,
            "control flow or stack operation failed");

    auto underflow = assemble_source("pop r0\nhalt\n");
    uvm::Vm underflow_vm(std::move(underflow));
    require_throws<uvm::RuntimeError>([&] { (void)underflow_vm.run(output); },
                                      "data stack underflow");
    require_throws<uvm::RuntimeError>([&] { (void)underflow_vm.run(output); }, "VM is faulted");

    auto bad_return = assemble_source("ret\nhalt\n");
    uvm::Vm return_vm(std::move(bad_return));
    require_throws<uvm::RuntimeError>([&] { (void)return_vm.run(output); }, "call stack underflow");

    auto data_overflow = assemble_source("movi r0, 1\nloop: push r0\njmp loop\n");
    uvm::Vm data_overflow_vm(std::move(data_overflow));
    require_throws<uvm::RuntimeError>(
        [&] { (void)data_overflow_vm.run(output, uvm::RunOptions{3'000}); }, "data stack overflow");

    auto call_overflow = assemble_source("loop: call loop\n");
    uvm::Vm call_overflow_vm(std::move(call_overflow));
    require_throws<uvm::RuntimeError>(
        [&] { (void)call_overflow_vm.run(output, uvm::RunOptions{2'000}); }, "call stack overflow");
}

void test_runtime_limits_and_faults() {
    auto loop = assemble_source("loop: jmp loop\n");
    uvm::Vm loop_vm(std::move(loop));
    std::ostringstream output;
    require_throws<uvm::RuntimeError>([&] { (void)loop_vm.run(output, uvm::RunOptions{5}); },
                                      "instruction limit exceeded");

    auto fallthrough = assemble_source("nop\n");
    uvm::Vm fallthrough_vm(std::move(fallthrough));
    require_throws<uvm::RuntimeError>([&] { (void)fallthrough_vm.run(output); },
                                      "instruction pointer is out of range");

    auto division = assemble_source("movi r0, 1\nmovi r1, 0\ndiv r2, r0, r1\nhalt\n");
    uvm::Vm division_vm(std::move(division));
    require_throws<uvm::RuntimeError>([&] { (void)division_vm.run(output); }, "division by zero");
    require_throws<uvm::RuntimeError>([&] { (void)division_vm.run(output); }, "VM is faulted");

    auto print = assemble_source("movi r0, 42\nprint r0\nhalt\n");
    uvm::Vm print_vm(std::move(print));
    std::ostream failed_output(nullptr);
    require_throws<uvm::RuntimeError>([&] { (void)print_vm.run(failed_output); },
                                      "failed to write output");
    require_throws<uvm::RuntimeError>([&] { (void)print_vm.run(output); }, "VM is faulted");
}

void test_framebuffer_bmp() {
    const auto program = assemble_source(R"(
        movi r0, 0
        movi r1, 0
        movi r2, 0x11223344
        pixel r0, r1, r2
        movi r0, -1
        pixel r0, r1, r2
        halt
    )");
    uvm::Vm vm(program);
    std::ostringstream output;
    (void)vm.run(output);
    require(vm.framebuffer()[0] == 0x11223344U, "PIXEL did not update the framebuffer");

    const auto nonce = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
                      ("uvm-framebuffer-" + std::to_string(nonce) + ".bmp");
    vm.save_framebuffer(path);
    std::ifstream input(path, std::ios::binary);
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(input),
                                           std::istreambuf_iterator<char>()};
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    require(bytes.size() == 65'590, "BMP size is wrong");
    require(bytes[0] == 0x42 && bytes[1] == 0x4D, "BMP magic is wrong");
    require(bytes[10] == 54, "BMP pixel offset is wrong");
    require(bytes[18] == 128 && bytes[19] == 0, "BMP width is wrong");
    require(bytes[22] == 128 && bytes[23] == 0xFF && bytes[24] == 0xFF && bytes[25] == 0xFF,
            "BMP must use a top-down height of -128");
    require(bytes[28] == 32, "BMP bit depth is wrong");
    require(bytes[54] == 0x44 && bytes[55] == 0x33 && bytes[56] == 0x22 && bytes[57] == 0x11,
            "BMP pixel is not encoded as BGRA");
}

} // namespace

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"format golden and round trip", test_format_golden_and_round_trip},
        {"malformed bytecode rejection", test_malformed_bytecode_is_rejected},
        {"assembler and disassembler", test_assembler_and_disassembler},
        {"Fibonacci integration", test_fibonacci},
        {"arithmetic and bitwise ISA", test_arithmetic_and_bitwise_isa},
        {"wrapping arithmetic", test_wrapping_arithmetic},
        {"memory and checked addresses", test_memory_and_checked_addresses},
        {"control flow and stacks", test_control_flow_and_stacks},
        {"runtime limits and faults", test_runtime_limits_and_faults},
        {"framebuffer BMP", test_framebuffer_bmp},
    };

    int failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "[PASS] " << name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
        }
    }
    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return 1;
    }
    std::cout << tests.size() << " tests passed\n";
    return 0;
}
