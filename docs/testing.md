# Testing and Validation

This project has two main validation paths:

- emulator smoke tests
- CPU-core verification against SingleStepTests

## Smoke Tests

Run:

```sh
make test
```

This runs `tests/test_boot.py`, which checks:

- the emulator boots to the CP/M-86 `A>` prompt
- scripted console input works
- `DIR` shows `CPM.SYS`
- the host debugger supports `exit`, `step`, and `go`

The smoke tests are black-box tests. They execute the built binary and interact with it via stdin/stdout.

## CPU SingleStepTests

Run:

```sh
make fetch-cpu-tests
make cpu-test
```

The harness is `tests/test_cpu_singlestep.py`. It:

- builds a temporary shared library from `src/cpu8086.c` and `src/cpu8086_testlib.c`
- loads the SingleStepTests JSON corpus
- executes one CPU step per test case
- compares final registers and RAM against the expected state

### Dataset Location

By default the harness looks for the dataset here:

```text
testdata/singlestep-8086/v1
```

You can override that with:

```sh
SINGLESTEP_8086_ROOT=/path/to/singlestep-8086
```

To populate the default repo-local path automatically:

```sh
make fetch-cpu-tests
```

The metadata file is expected at:

```text
$SINGLESTEP_8086_ROOT/v1/metadata.json
```

### Useful Commands

Run the default `normal` corpus:

```sh
python3 tests/test_cpu_singlestep.py
```

Run a wider status set:

```sh
python3 tests/test_cpu_singlestep.py --statuses normal,alias,prefix,undocumented,undefined,fpu
```

Run one opcode:

```sh
python3 tests/test_cpu_singlestep.py --opcode FF.6 --limit-cases 1000
```

Stop early after a few failures:

```sh
python3 tests/test_cpu_singlestep.py --stop-after-failures 20
```

### Notes

- The harness intentionally suppresses final RAM comparison for divide-exception cases that terminate in the `INT 0` handler (`CS=0000`, `IP=0400`).

## Tracing and Debugging

Boot normally:

```sh
./isbc86_12
```

Trace floppy-controller activity:

```sh
./isbc86_12 --trace-fdc
```

Trace every executed opcode:

```sh
./isbc86_12 --trace-exec
```

Start in the debugger:

```sh
./isbc86_12 --debug
```

Run with an instruction limit:

```sh
./isbc86_12 --max-instructions 12000000
```

## Boot Image Reconstruction

The ROM bootstrap loads:

- track 0 sector 1 to `0000:032A`
- track 0 sectors 2 through 26 to `0400:0000`
- track 1 sectors 1 through 26 to `04C8:0000`

To reconstruct the bootstrap image from the bundled system disk:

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
