# UVM1 bytecode format

UVM1 is a canonical little-endian format. Encoders and decoders operate on
bytes; C++ structure layout and host endianness are not part of the format.

## Header

The header is exactly 32 bytes.

| Offset | Size | Type | Field | Rule |
| ---: | ---: | --- | --- | --- |
| 0 | 4 | bytes | magic | ASCII `UVM1` |
| 4 | 2 | `u16` | version | `1` |
| 6 | 2 | `u16` | header size | `32` |
| 8 | 4 | `u32` | entry | Instruction index inside code |
| 12 | 4 | `u32` | code count | `1..65536` |
| 16 | 4 | `u32` | data count | `0..4096` cells |
| 20 | 4 | `u32` | flags | `0` |
| 24 | 4 | `u32` | reserved | `0` |
| 28 | 4 | `u32` | reserved | `0` |

Unknown versions, flags, and nonzero reserved fields are rejected.

## Instruction encoding

Each encoded instruction occupies exactly 16 bytes.

| Offset | Size | Type | Field |
| ---: | ---: | --- | --- |
| 0 | 1 | `u8` | opcode |
| 1 | 1 | `u8` | operand `a` |
| 2 | 1 | `u8` | operand `b` |
| 3 | 1 | `u8` | operand `c` |
| 4 | 8 | `i64` | immediate |
| 12 | 4 | `u32` | padding, must be zero |

Unused operands must be zero. This makes one program have one canonical
encoding and gives future versions room to assign explicit meanings.

Example: `movi r2, -2` is encoded as:

```text
01 02 00 00  fe ff ff ff ff ff ff ff  00 00 00 00
```

Operand use is defined by [the ISA](isa.md).

## Data segment

The code segment is followed by `data_count` little-endian signed 64-bit cells.
They initialize RAM at addresses `0..data_count-1`.

The file must end after the final data cell. Truncated segments and trailing
bytes are rejected.

## Validation order

The decoder performs these checks before it returns a `Program`:

1. header identity and canonical fields;
2. segment limits and entry point;
3. exact code and data lengths;
4. zero instruction padding;
5. absence of trailing bytes;
6. every opcode, used register, unused field, and control-flow target.

Execution begins only after the full program passes all six stages.
