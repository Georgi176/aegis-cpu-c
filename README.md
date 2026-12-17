# aegis-cpu-c

**Dual-Stack Capability-Tagged Microarchitecture & Gate-Level ALU Simulator in C11**

![CI](https://github.com/Georgi176/aegis-cpu-c/actions/workflows/ci.yml/badge.svg)

## Problem & Motivation

Roughly 70% of critical security vulnerabilities in modern systems software stem from spatial and temporal memory-safety bugs (buffer overflows, use-after-free, and Return-Oriented Programming). Conventional CPUs store return addresses on the same writable stack as user buffers and treat pointers as raw, unchecked integers.

## Architectural Innovation

`aegis-cpu-c` models a clean-slate C11 CPU microarchitecture that eliminates entire classes of memory exploits **in hardware** during the Fetch-Decode-Execute-Memory-Writeback pipeline:

1. **Gate-Level Digital Logic ALU**: Built bottom-up from `Half Adder` -> `Full Adder` -> 32-bit Ripple-Carry Adder/Subtractor (Two's Complement) with hardware `RFLAGS` (`ZF`, `CF`, `SF`, `OF`, `PF`).
2. **Hardware-Isolated Shadow Return Stack**: `CALL` and `RET` operate exclusively on a dedicated non-addressable shadow stack, neutralizing stack-smashing and ROP gadget chains.
3. **Epoch-Tagged Capability Pointers**: Every memory access (`CAP_LOAD`, `CAP_STORE`) is validated against hardware-managed `(base, limit, perms, epoch)` descriptors. Out-of-bounds accesses trap with `CAP_BOUNDS_VIOLATION`, and stale handles after `CAP_FREE` (even when the slot is reallocated) trap with `CAP_USE_AFTER_FREE`.

```text
+-----------------------------------------------------------------------+
|                        Aegis-CPU Microarchitecture                    |
|                                                                       |
|  [FETCH] --> [DECODE] --> [Gate-Level ALU (Half/Full Adder + RFLAGS)] |
|                                  |                                    |
|           +----------------------+----------------------+             |
|           v                                             v             |
|  [Shadow Return Stack]                     [Capability MMU Table]     |
|  (CALL/RET isolated                        (base, limit, perms,       |
|   from writable RAM)                        epoch -> Bounds & UAF)    |
+-----------------------------------------------------------------------+
```

## Build & Verify

```bash
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
./build/aegis-cpu
```

Compiled with `-std=c11 -Wall -Wextra -Wpedantic -Werror`, verified with `cppcheck` and `Valgrind` (0 leaks).
