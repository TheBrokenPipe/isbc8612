# iSBC86/12 CP/M-86 Emulator

This repository contains a C emulator for the Intel `iSBC 86/12` single-board computer and the `iSBC 204` floppy subsystem, with enough hardware modeled to boot and run the bundled CP/M-86 1.1 system disk images.

The emulator uses:

- a handwritten 8086 core
- register-level models for the `8251A`, `8253`, `8259A`, and the BLC 8538 printer USART
- an `8271`-style floppy controller model for the `iSBC 204`
- stdin/stdout for the console

## Status

Current capabilities:

- boots the bundled CP/M-86 system from the emulated ROM and disk images
- supports two floppy drives
- includes a host-side debugger with stepping, breakpoints, register edits, and memory inspection
- includes a smoke test suite and a CPU conformance harness for the 8086 core

Known limitations:

- no 8087 emulation
- no interrupt-driven runtime model; the bundled system runs in polling mode
- no floppy format/scan implementation
- no low-level deleted-sector fidelity in the raw disk image format

## Repository Layout

- `src/`: emulator source code
- `system/`: bundled ROM, disk images, and CP/M-86 source/binary materials used by this project
- `manuals/`: hardware and CP/M manuals referenced during implementation
- `tests/`: smoke tests and CPU verification harness
- `docs/`: hardware, testing, and repository documentation
- `isbc86_12.conf`: default runtime configuration

See [docs/repository.md](docs/repository.md) for a more detailed layout guide.

## Build

Requirements:

- a C compiler with C99 support, such as `gcc` or `clang`
- `make`
- `python3` for tests

Build the emulator:

```sh
make
```

The output binary is:

```sh
./isbc86_12
```

Useful build targets:

```sh
make help
make fetch-cpu-tests
make test
make cpu-test
make clean
```

## Quick Start

Run with the default configuration:

```sh
./isbc86_12
```

The default configuration file is [isbc86_12.conf](isbc86_12.conf), which points at the bundled assets under `system/`.

Default bundled runtime assets:

- ROM: `system/rom.bin`
- drive A: `system/disk1.img`
- drive B: `system/disk2.img`

## Configuration

The emulator reads `isbc86_12.conf` by default. You can override config values on the command line, or pass a config file directly as the first positional argument.

Supported config keys:

- `rom`: path to a 2 KiB, 4 KiB, 8 KiB, or 16 KiB ROM image
- `ram`: RAM size in KiB
- `drive_a`: path to drive A image
- `drive_a_wp`: `0` or `1`
- `drive_b`: path to drive B image
- `drive_b_wp`: `0` or `1`
- `console_input`: path to a scripted console input file
- `trace_fdc`: `true`/`false` or `1`/`0`
- `debug`: `true`/`false` or `1`/`0`
- `max_instructions`: instruction limit before the emulator exits

Supported CLI options:

- `<config-file>`: optional positional config file
- `--rom <file>`
- `--drive-a <file>`
- `--boot <file>`: alias for `--drive-a`
- `--drive-b <file>`
- `--console-input <file>`
- `--max-instructions <n>`
- `--trace-fdc`
- `--trace-exec`
- `--debug`

Notes:

- paths are not hardcoded to a developer machine; use repo-relative or absolute paths as appropriate for your environment
- the emulator requires a ROM path and RAM size, either from config or CLI
- ROM images must be exactly `2`, `4`, `8`, or `16` KiB; they are mapped at the top of the 1 MiB address space
- RAM sizes must be specified in `2` KiB increments; values below `32` KiB are raised to `32` KiB, and values above `1024 KiB - ROM size` are capped
- the bundled CP/M-86 setup expects at least `128` KiB of RAM

## Debugger

Press `Ctrl+E` at runtime to break into the host debugger. You can also start in the debugger with:

```sh
./isbc86_12 --debug
```

Debugger commands:

- `e`, `x`: exit the emulator
- `s`: single-step one instruction
- `g`: resume execution
- `c`: resume execution and inject `Ctrl+E` into the guest
- `r <reg> <hex>`: write a register
- `d <addr> [len]`: dump memory
- `m <addr> <hex>`: modify one byte
- `bp <addr>`: execute breakpoint
- `br <addr>`: memory-read breakpoint
- `bw <addr>`: memory-write breakpoint
- `bi <port>`: I/O read breakpoint
- `bo <port>`: I/O write breakpoint
- `bl`: list breakpoints
- `bd <n>` or `bd *`: delete breakpoints
- `?`: show help

Address syntax:

- `seg:off`, for example `ff00:0000`
- linear hex, for example `ff000`

## Testing

Smoke tests:

```sh
make test
```

This verifies:

- boot reaches the `A>` prompt
- scripted stdin works
- `DIR` lists `CPM.SYS`
- the host debugger supports `exit`, `step`, and `go`

CPU verification:

```sh
make fetch-cpu-tests
make cpu-test
```

The CPU harness builds a temporary shared library on demand and removes it when the run exits. By default it looks for the SingleStepTests dataset at:

```sh
testdata/singlestep-8086/v1
```

If your dataset lives elsewhere, set:

```sh
SINGLESTEP_8086_ROOT=/path/to/singlestep-8086
```

Example:

```sh
SINGLESTEP_8086_ROOT=/path/to/singlestep-8086 python3 tests/test_cpu_singlestep.py --statuses normal,alias,prefix,undocumented,undefined,fpu
```

If you want the repo to fetch the default dataset location for you:

```sh
make fetch-cpu-tests
```

More test details are in [docs/testing.md](docs/testing.md).

## Documentation

- [docs/hardware.md](docs/hardware.md): hardware model, I/O map, and implemented device behavior
- [docs/testing.md](docs/testing.md): build/test workflow, smoke tests, CPU verification, and tracing
- [docs/repository.md](docs/repository.md): code layout and bundled asset overview
- [AGENTS.md](AGENTS.md): contributor notes oriented toward agentic or scripted maintenance work

## Bundled Reference Material

The repository includes source and binary materials used to derive and validate the machine model:

- CP/M-86 ROM and BIOS sources under `system/cpm86/`
- ROM and floppy images under `system/`
- Intel hardware and CP/M manuals under `manuals/`

These are part of the implementation context, not required runtime dependencies beyond the ROM and disk images you choose to boot.
