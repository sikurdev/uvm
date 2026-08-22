# UVM instruction set

This document specifies the UVM1 execution model. Bytecode that violates an
operand rule is rejected before execution.

## Machine state

- Registers: 16 signed 64-bit values, initially zero.
- RAM: 4,096 signed 64-bit cells. The data segment initializes cells starting at
  address zero; remaining cells start at zero.
- Data stack: 1,024 signed 64-bit values, initially empty.
- Call stack: 1,024 instruction addresses, initially empty.
- Framebuffer: 128x128 32-bit pixels, initially transparent black.
- Instruction pointer: the program header's `entry` value.

RAM addresses count cells, not bytes. Control-flow targets are absolute
instruction indices.

## Integer semantics

`ADD`, `SUB`, and `MUL` wrap modulo 2^64. Bit patterns are interpreted as signed
two's-complement values when read through a register. This definition does not
depend on C++ signed-overflow behavior.

`DIV` truncates toward zero. `MOD` has the corresponding signed remainder.
Division or remainder by zero traps. `INT64_MIN / -1` returns `INT64_MIN`, and
`INT64_MIN % -1` returns zero.

`CMP` compares signed values and writes exactly `-1`, `0`, or `1`. `SHL` and
`SHR` use the low six bits of the count register. `SHR` is a logical right
shift.

Effective addresses use checked signed addition. Overflow or a result outside
`0..4095` traps.

## Instructions

| Code | Assembly | Effect | Runtime fault |
| ---: | --- | --- | --- |
| `00` | `nop` | No operation | — |
| `01` | `movi rd, imm` | `rd = imm` | — |
| `02` | `mov rd, rs` | `rd = rs` | — |
| `03` | `load rd, [base + offset]` | Load one RAM cell | Address overflow/range |
| `04` | `store rs, [base + offset]` | Store one RAM cell | Address overflow/range |
| `05` | `add rd, ra, rb` | Wrapping addition | — |
| `06` | `sub rd, ra, rb` | Wrapping subtraction | — |
| `07` | `cmp rd, ra, rb` | Signed three-way comparison | — |
| `08` | `jmp target` | Unconditional jump | — |
| `09` | `jz r, target` | Jump when `r == 0` | — |
| `0A` | `jnz r, target` | Jump when `r != 0` | — |
| `0B` | `print r` | Write signed decimal value and newline | Host output failure |
| `0C` | `halt` | Stop successfully | — |
| `0D` | `pixel x, y, color` | Set one framebuffer pixel | — |
| `0E` | reserved | Removed prototype file-I/O instruction | Verifier rejection |
| `0F` | `mul rd, ra, rb` | Wrapping multiplication | — |
| `10` | `div rd, ra, rb` | Signed division | Division by zero |
| `11` | `mod rd, ra, rb` | Signed remainder | Remainder by zero |
| `12` | `and rd, ra, rb` | Bitwise AND | — |
| `13` | `or rd, ra, rb` | Bitwise OR | — |
| `14` | `xor rd, ra, rb` | Bitwise XOR | — |
| `15` | `shl rd, value, count` | Logical left shift | — |
| `16` | `shr rd, value, count` | Logical right shift | — |
| `17` | `printc r` | Write the low eight bits as one byte | Host output failure |
| `18` | `call target` | Push return address and jump | Call-stack overflow |
| `19` | `ret` | Pop return address and jump | Call-stack underflow |
| `1A` | `push r` | Push a value | Data-stack overflow |
| `1B` | `pop r` | Pop into a register | Data-stack underflow |

The verifier guarantees that every encoded register is in `r0..r15` and every
static target points into the code segment. These conditions cannot fault at
runtime.

## Framebuffer

Coordinates start at the top-left. An out-of-range `PIXEL` is a defined no-op.
Colors use `0xAARRGGBB`; BMP export writes explicit `B`, `G`, `R`, `A` bytes and
does not depend on host endianness.

Bytecode has no host file-I/O instruction. The embedding host owns output
capabilities. The CLI exposes framebuffer export through `--framebuffer PATH`.

## Termination

`HALT` is the only successful guest termination. Falling past the code segment,
exceeding the instruction budget, stack faults, memory faults, and arithmetic
faults stop execution with a nonzero CLI status. A runtime fault is terminal for
that `Vm` instance; a later `run()` call reports that the machine is faulted.
