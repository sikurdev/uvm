# Security policy

## Scope

UVM validates bytecode before execution and applies fixed memory and stack
limits. The CLI also applies a finite instruction budget. Guest programs cannot
open files or select framebuffer output paths.

These controls do not make UVM an OS security boundary. A memory-safety bug in
the native C++ decoder, verifier, or runtime could still affect the host
process. Run bytecode from hostile sources inside an operating-system sandbox
when that distinction matters.

Program output can consume host disk or pipe capacity within the configured
instruction budget. Embedders should supply a bounded output stream when they
need a stricter output quota.

## Reporting a vulnerability

Do not publish exploitable details in a normal issue. If the repository's
Security tab offers private reporting, use its
[vulnerability report form](https://github.com/sikurdev/uvm/security/advisories/new).
If that form is unavailable, open a minimal issue asking the maintainer for a
private contact channel and omit the vulnerability details. A private report
should include:

- the affected commit;
- a minimal bytecode or assembly reproducer;
- compiler and operating system;
- sanitizer output or a stack trace when available.

Non-sensitive correctness bugs can use the public issue tracker.
