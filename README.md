# ARM Cortex-M7 Runtime Benchmark

**Deterministic bare-metal runtime estimation — no hardware required.**

Cross-compile a C++ library for ARM Cortex-M7, run it inside a QEMU emulator,
and get reproducible, tick-accurate timing — all inside Docker.

---

## Table of Contents

- [Idea](#idea)
- [How It Works](#how-it-works)
- [Repository Layout](#repository-layout)
- [Prerequisites](#prerequisites)
- [Quick Start](#quick-start)
- [Build & Run Instructions](#build--run-instructions)
- [Configuration](#configuration)
- [Understanding the Output](#understanding-the-output)
- [Architecture Details](#architecture-details)
- [Adding Your Own Code](#adding-your-own-code)
- [Limitations](#limitations)

---

## Idea

Profiling C++ code on an ARM Cortex-M7 typically requires physical hardware.
This project eliminates that requirement by combining:

- A **bare-metal cross-compilation** toolchain (`arm-none-eabi-gcc`)
- A **QEMU system emulator** modelling the ARM MPS2-AN500 board
- **Deterministic instruction counting** (`-icount`) for reproducible timing
- A **hardware timer** (CMSDK DualTimer) for tick-accurate measurement

The result is a fully containerised workflow that outputs real timing estimates
from a single `docker run` command.

```
┌──────────────────────────────────────────────────────────────────┐
│                        Host Machine                              │
│                                                                  │
│  ┌────────────────────────────────────────────────────────────┐  │
│  │                   Docker Container                         │  │
│  │                                                            │  │
│  │  ┌──────────┐    ┌───────────┐    ┌─────────────────────┐ │  │
│  │  │  Conan   │───▶│   CMake   │───▶│  arm-none-eabi-gcc  │ │  │
│  │  │ (deps)   │    │  + Ninja  │    │  (cross-compile)    │ │  │
│  │  └──────────┘    └───────────┘    └────────┬────────────┘ │  │
│  │                                            │ .elf         │  │
│  │                                            ▼              │  │
│  │                                   ┌────────────────────┐  │  │
│  │                                   │   QEMU mps2-an500  │  │  │
│  │                                   │  (Cortex-M7 + ARM  │  │  │
│  │                                   │   DualTimer + semi- │  │  │
│  │                                   │   hosting output)   │  │  │
│  │                                   └────────┬───────────┘  │  │
│  │                                            │ stdout       │  │
│  └────────────────────────────────────────────┼──────────────┘  │
│                                               ▼                  │
│                                     benchmark results            │
└──────────────────────────────────────────────────────────────────┘
```

---

## How It Works

### Build Pipeline

```
conanfile.py          profiles/armv7em        cmake/toolchains/arm-gcc.cmake
     │                      │                          │
     └──────────┬───────────┘                          │
                ▼                                      │
        conan install  ──────────────────▶  CMakeToolchain
                                                       │
                                                       ▼
                                            cmake -G Ninja
                                                       │
                               ┌───────────────────────┤
                               ▼                       ▼
                       src/lib/              src/firmware/
                     simple_math.a         benchmark_m7.elf
                          │                  (main.cpp +
                          │                   startup_m7.S +
                          └──────────────────▶ linker script)
```

1. **Conan** detects the build host and applies the `armv7em` cross-compilation profile
2. **CMake + Ninja** builds two targets using `arm-none-eabi-gcc`:
   - `simple_math` — static library containing the function under test
   - `benchmark_m7.elf` — bare-metal firmware that benchmarks the library
3. **`arm-none-eabi-size`** prints the final binary size

### Execution Pipeline

```
benchmark_m7.elf
       │
       ▼
┌──────────────────────────────────────────────┐
│            QEMU  (qemu-system-arm)           │
│                                              │
│  Machine : mps2-an500                        │
│  CPU     : cortex-m7  (Thumb-2 mode)         │
│  Timer   : CMSDK DualTimer @ 0x40002000      │
│  Clock   : SYSCLK 25 MHz (40 ns/tick)        │
│  Mode    : -icount shift=N (deterministic)   │
│                                              │
│  ┌──────────────┐   BKPT 0xAB   ┌────────┐  │
│  │  Firmware     │──────────────▶│ Semi-  │  │
│  │  (benchmark   │   SYS_WRITE0  │ host   │──┼──▶ stdout
│  │   loop)       │   SYS_EXIT    │ layer  │  │
│  └──────────────┘               └────────┘  │
└──────────────────────────────────────────────┘
```

1. **QEMU** loads the ELF into emulated flash at `0x00000000`
2. The **vector table** provides the initial stack pointer and `Reset_Handler` address
3. `Reset_Handler` copies `.data`, zeros `.bss`, calls `SystemInit()`, then `main()`
4. `main()` initialises the **CMSDK DualTimer** as a 32-bit free-running countdown
5. The benchmark loop runs `mix_accumulate()` 10,000 times, measuring elapsed ticks
6. Results are printed via **ARM semihosting** (`BKPT 0xAB` with `SYS_WRITE0`)
7. The firmware calls `SYS_EXIT` to cleanly terminate QEMU

---

## Repository Layout

```
arm_runtime/
├── CMakeLists.txt                  # Top-level CMake project
├── conanfile.py                    # Conan recipe (deps + toolchain generation)
├── docker/
│   ├── Dockerfile                  # Ubuntu 24.04 + ARM toolchain + QEMU
│   └── entrypoint.sh               # Container entry point
├── profiles/
│   └── armv7em                     # Conan host profile (baremetal/armv7/gcc13)
├── cmake/
│   └── toolchains/
│       └── arm-gcc.cmake           # CMake cross-compilation toolchain file
├── scripts/
│   ├── build.sh                    # One-shot build: conan install → cmake → ninja
│   └── run_qemu.sh                 # Run firmware in QEMU with configurable icount
├── src/
│   ├── lib/
│   │   ├── CMakeLists.txt          # Static library target
│   │   ├── simple_math.h           # Library header
│   │   └── simple_math.cpp         # mix_accumulate(): XOR-shift hash + multiply
│   └── firmware/
│       ├── CMakeLists.txt          # Firmware ELF target + linker script
│       ├── main.cpp                # Benchmark entry: timer init, loop, semihost output
│       ├── startup_m7.S            # Vector table + Reset_Handler (Thumb-2)
│       ├── system_m7.c             # SystemInit() stub
│       └── mps2_an500.ld           # Linker script: FLASH @ 0x0, RAM @ 0x20000000
└── README.md
```

---

## Prerequisites

- **Docker** (version 20.10 or later)
- No ARM toolchain, QEMU, or Conan needed on the host — everything runs inside the container

---

## Quick Start

```bash
# 1. Build the Docker image (one-time)
docker build -f docker/Dockerfile -t arm-m7-runtime .

# 2. Build the firmware and run the benchmark
docker run --rm -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "./scripts/build.sh && ./scripts/run_qemu.sh"
```

Expected output:

```
QEMU: icount shift=0  (1 instr = 1 ns, vCPU ≈ 1000 MHz)
ARM M7 benchmark start
iterations=10000 total_ticks=4000 ticks_per_call=0 total_ns=160000 ns_per_call=16 sink=2834784003
```

---

## Build & Run Instructions

### Step 1 — Build the Docker Image

```bash
docker build -f docker/Dockerfile -t arm-m7-runtime .
```

**What this installs inside the container:**

| Package | Purpose |
|---------|---------|
| `gcc-arm-none-eabi` | ARM Cortex-M cross-compiler (GCC 13) |
| `libnewlib-arm-none-eabi` | Minimal C library for bare-metal |
| `libstdc++-arm-none-eabi-newlib` | C++ standard library headers (`<cstdint>`, etc.) |
| `qemu-system-arm` | ARM system emulator (QEMU 8.2) |
| `cmake` + `ninja-build` | Build system |
| `conan` (pip) | C++ package manager |

### Step 2 — Build the Firmware

```bash
docker run --rm -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "./scripts/build.sh"
```

This runs inside the container:
1. `conan install` — applies the `armv7em` host profile and generates the CMake toolchain
2. `cmake -G Ninja` — configures with `arm-gcc.cmake` cross-compilation toolchain
3. `cmake --build` — compiles everything with `-O3` optimisation
4. `arm-none-eabi-size` — prints the binary size (text/data/bss)

**Build output location:** `build/arm_m7/src/firmware/benchmark_m7.elf`

### Step 3 — Run the Benchmark

```bash
docker run --rm -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "./scripts/run_qemu.sh"
```

Or combine both steps:

```bash
docker run --rm -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "./scripts/build.sh && ./scripts/run_qemu.sh"
```

### Clean Build

```bash
docker run --rm -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "rm -rf build/arm_m7 && ./scripts/build.sh && ./scripts/run_qemu.sh"
```

---

## Configuration

### Environment Variables

All configuration is done via environment variables passed to `docker run -e`:

| Variable | Default | Description |
|----------|---------|-------------|
| `ICOUNT_SHIFT` | `0` | QEMU virtual CPU speed: `1 instr = 2^N ns` |
| `QEMU_TIMEOUT` | `30` | Max seconds before QEMU is killed |

### Virtual CPU Speed (`ICOUNT_SHIFT`)

The `-icount shift=N` flag controls how fast the virtual CPU runs relative
to the 25 MHz timer. This makes the execution **deterministic** — the same
binary always produces identical tick counts.

```
                     QEMU Timing Model
   ┌─────────────────────────────────────────────────┐
   │                                                 │
   │  Virtual CPU:  1 instruction = 2^N nanoseconds  │
   │  Timer clock:  25 MHz = 1 tick every 40 ns      │
   │                                                 │
   │  Instructions per tick = 40 / 2^N               │
   │                                                 │
   └─────────────────────────────────────────────────┘
```

| `ICOUNT_SHIFT` | Virtual CPU | Instr / tick | Use case |
|:-:|:-:|:-:|:--|
| `0` | 1 GHz | 40 | Fast execution, lower tick resolution |
| `1` | 500 MHz | 20 | Balanced |
| `2` | 250 MHz | 10 | Higher tick resolution |
| `3` | 125 MHz | 5 | Maximum resolution per tick |

**Example — run at 250 MHz virtual CPU:**

```bash
docker run --rm -e ICOUNT_SHIFT=2 -v "$PWD":/workspace arm-m7-runtime \
  bash -lc "./scripts/run_qemu.sh"
```

**Comparison of shift values** (same binary, deterministic results):

```
shift=0 → total_ticks=4000   ns_per_call=16   (1 GHz)
shift=2 → total_ticks=16000  ns_per_call=64   (250 MHz)
```

The tick count scales by exactly `2^N`, and `sink` remains identical, proving
determinism.

### Firmware-Level Configuration

These constants are defined in `src/firmware/main.cpp`:

| Constant | Value | Description |
|----------|-------|-------------|
| `DUALTIMER_BASE` | `0x40002000` | CMSDK DualTimer base address (MPS2-AN500) |
| `SYSCLK_HZ` | `25000000` | Timer clock frequency (25 MHz, QEMU-fixed) |
| `iterations` | `10000` | Number of benchmark iterations |

### Compiler Optimisation

Set in `src/firmware/CMakeLists.txt` and `src/lib/CMakeLists.txt`:

```cmake
target_compile_options(benchmark_m7.elf PRIVATE -O3)
target_compile_options(simple_math PRIVATE -O3)
```

Change to `-O0`, `-O1`, `-O2`, or `-Os` to measure optimisation impact.

### Memory Map

Defined in the linker script `src/firmware/mps2_an500.ld`:

```
┌──────────────────────────────────────────────────────┐
│ Region  │  Start       │  Size  │  Contents          │
├─────────┼──────────────┼────────┼────────────────────┤
│ FLASH   │ 0x00000000   │  4 MB  │ Vector table,      │
│         │              │        │ .text, .rodata      │
├─────────┼──────────────┼────────┼────────────────────┤
│ RAM     │ 0x20000000   │  4 MB  │ .data, .bss,       │
│         │              │        │ stack (top-down)    │
└──────────────────────────────────────────────────────┘
         Stack pointer: 0x20400000 (top of RAM)
```

---

## Understanding the Output

```
QEMU: icount shift=0  (1 instr = 1 ns, vCPU ≈ 1000 MHz)
ARM M7 benchmark start
iterations=10000 total_ticks=4000 ticks_per_call=0 total_ns=160000 ns_per_call=16 sink=2834784003
```

| Field | Meaning |
|-------|---------|
| `iterations` | Number of times `mix_accumulate()` was called |
| `total_ticks` | Elapsed CMSDK DualTimer ticks (25 MHz clock) |
| `ticks_per_call` | `total_ticks / iterations` (integer, may be 0 for fast functions) |
| `total_ns` | `total_ticks × 40` — total nanoseconds at 25 MHz |
| `ns_per_call` | `total_ns / iterations` — nanoseconds per function call |
| `sink` | XOR accumulator value (prevents dead-code elimination) |

### Interpreting the Results

- **Results are deterministic** — running the same binary with the same `ICOUNT_SHIFT` always produces identical output
- **Relative comparisons are valid** — if function A takes 16 ns and function B takes 32 ns, B is ~2× slower
- **Absolute nanoseconds are emulator-estimated** — real Cortex-M7 hardware (e.g., STM32F7 at 216 MHz) will differ due to pipeline stalls, flash wait states, and cache behaviour

---

## Architecture Details

### Toolchain

```
arm-none-eabi-gcc 13.2.1
├── Target CPU  : cortex-m7
├── ISA         : Thumb-2 (-mthumb)
├── C Standard  : C11
├── C++ Standard: C++17
├── Exceptions  : disabled (-fno-exceptions)
├── RTTI        : disabled (-fno-rtti)
└── Sections    : -ffunction-sections -fdata-sections + --gc-sections
```

### Startup Sequence

```
Power-on / QEMU reset
        │
        ▼
┌───────────────┐
│ Vector Table  │  g_pfnVectors @ 0x00000000
│  [0] = _estack│  Initial stack pointer
│  [1] = Reset  │  Reset_Handler address (Thumb bit set)
└───────┬───────┘
        │
        ▼
┌───────────────┐
│ Reset_Handler │
│  1. Copy .data│  FLASH → RAM
│  2. Zero .bss │
│  3. SystemInit│  (no-op in QEMU)
│  4. main()    │
└───────┬───────┘
        │
        ▼
┌───────────────┐
│    main()     │
│ 1. timer_init │  Configure DualTimer (32-bit countdown)
│ 2. Loop 10000×│  mix_accumulate(i + sink)
│ 3. Read timer │  Calculate elapsed ticks
│ 4. Semihost   │  Print results via BKPT 0xAB
│ 5. SYS_EXIT   │  Clean QEMU shutdown
└───────────────┘
```

### Semihosting

The firmware communicates with the host through ARM semihosting — a debug
protocol where `BKPT 0xAB` traps into QEMU, which reads `R0` (operation)
and `R1` (parameter):

| Operation | R0 | R1 | Description |
|-----------|----|----|-------------|
| `SYS_WRITE0` | `0x04` | pointer to null-terminated string | Print string to host stdout |
| `SYS_EXIT` | `0x18` | `0x20026` (ApplicationExit) | Terminate QEMU cleanly |

### Function Under Test

`simple_math::mix_accumulate()` — a XOR-shift hash with Fibonacci hashing:

```cpp
uint32_t mix_accumulate(uint32_t x) {
    x ^= (x << 13);      // xorshift step 1
    x ^= (x >> 17);      // xorshift step 2
    x ^= (x << 5);       // xorshift step 3
    return (x * 2654435761u) + 97u;   // Fibonacci hash + offset
}
```

This compiles to ~6 Thumb-2 instructions — a deliberately small function to
demonstrate the framework's measurement granularity.

---

## Adding Your Own Code

### Replace the Library Function

1. Edit `src/lib/simple_math.cpp` with your function
2. Update `src/lib/simple_math.h` with the new signature
3. Update the call in `src/firmware/main.cpp` inside the benchmark loop:
   ```cpp
   for (std::uint32_t i = 0; i < iterations; ++i) {
       sink ^= your_function(i + sink);   // ← replace here
   }
   ```
4. Rebuild and run

### Add New Source Files

1. Add `.cpp`/`.h` files to `src/lib/`
2. Update `src/lib/CMakeLists.txt`:
   ```cmake
   add_library(simple_math STATIC
       simple_math.cpp
       your_new_file.cpp    # ← add here
   )
   ```

### Change Iteration Count

Edit the `iterations` constant in `src/firmware/main.cpp`:

```cpp
constexpr std::uint32_t iterations = 100000;  // ← change here
```

---

## Limitations

- **No DWT cycle counter** — QEMU's MPS2-AN500 does not emulate the Cortex-M7 DWT (Data Watchpoint and Trace). The CMSDK DualTimer is used instead, which has lower resolution (1 tick = 40 instructions at `shift=0`).
  > *In plain terms:* The real chip has a built-in "stopwatch" that counts every single clock tick. QEMU doesn't have it, so we use a different timer that's less precise — like measuring a 100 m sprint with a wall clock instead of a sports stopwatch.

- **No pipeline modelling** — QEMU executes instructions sequentially; real Cortex-M7 has a 6-stage dual-issue pipeline with branch prediction.
  > *In plain terms:* A real CPU can work on multiple instructions at the same time, like an assembly line in a factory. QEMU does them one at a time, like a single worker doing everything alone. The timing won't reflect the speedups (or slowdowns from pipeline stalls) you'd see on real hardware.

- **No cache effects** — QEMU does not model I-cache, D-cache, or flash wait states that significantly affect real-world performance.
  > *In plain terms:* Real chips have small, fast memory (cache) close to the CPU. Reading from cache is fast; reading from main memory is slow. QEMU treats all memory access as equally fast. On real hardware, a function that fits in cache might run 10× faster than one that doesn't — QEMU won't show that difference.

- **No FPU timing** — Floating-point operations are emulated correctly but not cycle-accurately.
  > *In plain terms:* If your code uses floating-point math (decimals like `3.14`), QEMU will compute the correct answer, but it won't tell you how long it actually takes. On a real chip, a floating-point multiply might take 3 cycles while an add takes 1 — QEMU treats them the same.

- **Integer-only formatting** — The semihost output uses integer division, so `ticks_per_call` may truncate to 0 for very fast functions; use `total_ticks` / `total_ns` for aggregate accuracy.
  > *In plain terms:* The output prints whole numbers only. If your function takes 0.4 ticks per call, it shows `ticks_per_call=0` (rounded down). The totals (`total_ticks`, `total_ns`) are still accurate — just divide them yourself for the real average.

- **Timer clock is fixed** — The SYSCLK (25 MHz) is hardcoded in QEMU's MPS2-AN500 model and cannot be changed; use `ICOUNT_SHIFT` to adjust virtual CPU speed instead.
  > *In plain terms:* The timer always runs at 25 MHz — this is baked into QEMU's board model and can't be changed. You can make the virtual CPU faster or slower (`ICOUNT_SHIFT`), but the stopwatch always ticks at the same rate.
