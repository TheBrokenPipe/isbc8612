# AGENTS.md

This file is for maintainers and automation working on this repository.

## Build

- Build the emulator with `make`.
- The output binary is `./isbc86_12`.
- Use `make help` to list the main build and test targets.

## Runtime Defaults

- The default runtime configuration is `isbc86_12.conf`.
- The bundled config uses repo-relative assets:
  - `system/rom.bin`
  - `system/disk1.img`
  - `system/disk2.img`

## Test

- Run `make test` for the smoke suite.
- Run `make cpu-test` for the CPU SingleStepTests harness.
- Run `make fetch-cpu-tests` to clone or update the default repo-local SingleStepTests dataset.

## CPU Verification

- The 8086 core is in `src/cpu8086.c`.
- The ctypes bridge used by the harness is `src/cpu8086_testlib.c`.
- The harness is `tests/test_cpu_singlestep.py`.
- The harness builds a temporary shared library on demand.
- By default, the harness looks for the SingleStepTests dataset at:
  - `testdata/singlestep-8086/v1`
- Override the dataset location with:
  - `SINGLESTEP_8086_ROOT=/path/to/singlestep-8086`

Useful commands:

- `python3 tests/test_cpu_singlestep.py`
- `python3 tests/test_cpu_singlestep.py --statuses normal,alias,prefix,undocumented,undefined,fpu`
- `python3 tests/test_cpu_singlestep.py --opcode FF.6 --limit-cases 1000`

Notes:

- The harness suppresses final RAM comparison for divide-exception cases that end in the `INT 0` handler at `CS=0000`, `IP=0400`.

## Smoke Suite

`tests/test_boot.py` checks:

- boot to `A>`
- scripted console input
- `DIR` listing of `CPM.SYS`
- host debugger `exit`, `step`, and `go`

## Code Layout

- `src/main.c`: entry point
- `src/config.*`: config file and CLI parsing
- `src/machine.*`: machine wiring, runtime loop, debugger, breakpoints
- `src/cpu8086.*`: CPU core
- `src/memory.*`: memory map
- `src/io.*`: I/O dispatch and host console integration
- `src/fdc204.*`: iSBC 204 floppy controller model
- `src/usart8251.*`: console USART model
- `src/pit8253.*`: PIT model
- `src/pic8259.*`: PIC model
- `src/blc8538.*`: printer-port model

## Debugger

- Press `Ctrl+E` at runtime to enter the host debugger.
- Start directly in the debugger with `./isbc86_12 --debug`.

Debugger commands:

- `e`, `x`: exit emulator
- `s`: single-step one instruction
- `g`: resume execution
- `c`: resume execution and inject guest `Ctrl+E`
- `r <reg> <hex>`: write register
- `d <addr> [len]`: dump memory
- `m <addr> <hex>`: modify one byte
- `bp`, `br`, `bw`, `bi`, `bo`, `bl`, `bd`: breakpoint management
- `?`: help

## Tracing

- FDC trace:
  - `./isbc86_12 --trace-fdc`
- instruction trace:
  - `./isbc86_12 --trace-exec`
- hard instruction cap:
  - `./isbc86_12 --max-instructions 12000000`

## Boot Image Debugging

The ROM bootstrap loads:

- track 0 sector 1 to `0000:032A`
- track 0 sectors 2 through 26 to `0400:0000`
- track 1 sectors 1 through 26 to `04C8:0000`

To reconstruct that bootstrap image from the bundled disk:

```sh
python3 - <<'PY'
from pathlib import Path
img = Path("system/disk1.img").read_bytes()
out = bytearray()
sector_size = 128
sectors_per_track = 26
for sec in range(2, 27):
    off = ((0 * sectors_per_track) + (sec - 1)) * sector_size
    out += img[off:off + sector_size]
for sec in range(1, 27):
    off = ((1 * sectors_per_track) + (sec - 1)) * sector_size
    out += img[off:off + sector_size]
Path("bootstrap.bin").write_bytes(out)
print(len(out))
PY
```

Disassemble it:

```sh
objdump -D -b binary -mi8086 --adjust-vma=0x4000 bootstrap.bin
```

## Documentation

- `README.md`: public project overview
- `docs/hardware.md`: machine model and I/O map
- `docs/testing.md`: test workflow
- `docs/repository.md`: repository layout
