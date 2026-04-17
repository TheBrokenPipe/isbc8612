# Repository Guide

## Top Level

- `README.md`: user-facing project overview
- `AGENTS.md`: maintainer and automation notes
- `Makefile`: build and test entry points
- `isbc86_12.conf`: default runtime configuration
- `system/`: bundled ROM, disk images, and CP/M-86 materials
- `manuals/`: hardware and operating-system manuals
- `docs/`: project documentation
- `tests/`: smoke tests and CPU verification harness
- `src/`: emulator implementation

## Source Layout

- `src/main.c`: program entry point
- `src/config.c`, `src/config.h`: config-file and CLI parsing
- `src/machine.c`, `src/machine.h`: top-level machine wiring, debugger, breakpoint handling, runtime loop
- `src/cpu8086.c`, `src/cpu8086.h`: 8086 CPU core
- `src/cpu8086_testlib.c`: C API used by the Python CPU test harness
- `src/memory.c`, `src/memory.h`: RAM/ROM memory map
- `src/io.c`, `src/io.h`: I/O dispatch and host console bridging
- `src/fdc204.c`, `src/fdc204.h`: iSBC 204 floppy subsystem
- `src/usart8251.c`, `src/usart8251.h`: Intel 8251A console USART
- `src/pit8253.c`, `src/pit8253.h`: Intel 8253 PIT
- `src/pic8259.c`, `src/pic8259.h`: Intel 8259A PIC
- `src/blc8538.c`, `src/blc8538.h`: BLC 8538 printer-port model

## Bundled Runtime Assets

- `system/rom.bin`: default ROM image used by the shipped config
- `system/disk1.img`: default drive A image
- `system/disk2.img`: default drive B image

These are referenced by `isbc86_12.conf`. They are repo-relative and can be replaced or overridden with CLI options.

## CP/M-86 Materials

`system/cpm86/` contains the CP/M-86 materials used to derive and validate the emulator, including:

- ROM source
- BIOS source
- loader source
- disk utilities
- bundled binaries and command files

These files are documentation and implementation references. The emulator itself only needs the ROM and disk images you choose to boot.

## Manuals

`manuals/` contains the reference manuals used during implementation, including:

- Intel `iSBC 86/12`
- Intel `iSBC 204`
- CP/M-86 system, user, programmer, and release-note manuals

## Tests

- `tests/test_boot.py`: smoke tests for boot, console scripting, and debugger entry
- `tests/test_cpu_singlestep.py`: CPU verification harness against SingleStepTests
- `tests/dir.in`: small scripted console-input file used by the smoke tests

## Build Artifacts

Notable generated files:

- `isbc86_12`: built emulator binary
- `bootstrap.bin`: optional analysis artifact if you reconstruct the ROM-loaded bootstrap image manually
