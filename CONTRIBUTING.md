# Contributing

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DUVM_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure --no-tests=error
```

Run the sanitizer configuration before submitting changes to the decoder,
verifier, assembler, or execution loop:

```sh
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug \
  -DUVM_ENABLE_SANITIZERS=ON -DUVM_WARNINGS_AS_ERRORS=ON
cmake --build build-sanitize --parallel
ctest --test-dir build-sanitize --output-on-failure --no-tests=error
```

## Change rules

- Preserve canonical little-endian encoding unless the format version changes.
- Add malformed-input tests for every new encoded field or operand.
- Define overflow, bounds, and fault behavior before adding an instruction.
- Keep guest host capabilities out of the ISA. Expose them through the embedding
  API or CLI.
- Update `docs/isa.md`, the assembler, verifier, runtime, disassembler, and tests
  together when changing the ISA.

Use focused commits. Generated executables and `.uvm` files do not belong in the
repository.
