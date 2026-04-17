#!/usr/bin/env python3

import argparse
import ctypes
import gzip
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
DATASET_ROOT = Path(
    os.environ.get(
        "SINGLESTEP_8086_ROOT",
        ROOT / "testdata" / "singlestep-8086",
    )
)
JSON_ROOT = DATASET_ROOT / "v1"
METADATA_PATH = JSON_ROOT / "metadata.json"


class CpuRegs(ctypes.Structure):
    _fields_ = [
        ("ax", ctypes.c_uint16),
        ("bx", ctypes.c_uint16),
        ("cx", ctypes.c_uint16),
        ("dx", ctypes.c_uint16),
        ("sp", ctypes.c_uint16),
        ("bp", ctypes.c_uint16),
        ("si", ctypes.c_uint16),
        ("di", ctypes.c_uint16),
        ("cs", ctypes.c_uint16),
        ("ds", ctypes.c_uint16),
        ("es", ctypes.c_uint16),
        ("ss", ctypes.c_uint16),
        ("ip", ctypes.c_uint16),
        ("flags", ctypes.c_uint16),
    ]


REG_NAMES = [name for name, _ctype in CpuRegs._fields_]


def build_test_lib(lib_path):
    cmd = [
        "cc",
        "-O2",
        "-std=gnu99",
        "-D_DEFAULT_SOURCE",
        "-shared",
        "-fPIC",
        "-Isrc",
        "-o",
        str(lib_path),
        "src/cpu8086.c",
        "src/cpu8086_testlib.c",
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def load_lib(lib_path):
    build_test_lib(lib_path)
    lib = ctypes.CDLL(str(lib_path))
    lib.cpu8086_test_create.restype = ctypes.c_void_p
    lib.cpu8086_test_destroy.argtypes = [ctypes.c_void_p]
    lib.cpu8086_test_clear.argtypes = [ctypes.c_void_p]
    lib.cpu8086_test_set_regs.argtypes = [ctypes.c_void_p, ctypes.POINTER(CpuRegs)]
    lib.cpu8086_test_get_regs.argtypes = [ctypes.c_void_p, ctypes.POINTER(CpuRegs)]
    lib.cpu8086_test_set_mem8.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint8]
    lib.cpu8086_test_get_mem8.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
    lib.cpu8086_test_get_mem8.restype = ctypes.c_uint8
    lib.cpu8086_test_step.argtypes = [ctypes.c_void_p]
    lib.cpu8086_test_step.restype = ctypes.c_int
    return lib


def opcode_name_from_path(path):
    name = path.name
    if name.endswith(".json.gz"):
        return name[:-8]
    return path.stem


def lookup_opcode_meta(metadata, opcode_name):
    parts = opcode_name.upper().split(".")
    entry = metadata["opcodes"][parts[0]]
    if len(parts) > 1:
        entry = entry.get("reg", {}).get(parts[1], entry)
    return entry


def flags_mask_for(metadata, opcode_name):
    return int(lookup_opcode_meta(metadata, opcode_name).get("flags-mask", 0xFFFF))


def opcode_status(metadata, opcode_name):
    return lookup_opcode_meta(metadata, opcode_name).get("status", "normal")


def file_matches_status(metadata, opcode_name, statuses):
    parts = opcode_name.upper().split(".")
    entry = metadata["opcodes"][parts[0]]
    if len(parts) > 1:
        subentry = entry.get("reg", {}).get(parts[1])
        if subentry is not None:
            return subentry.get("status", entry.get("status", "normal")) in statuses
    if entry.get("status", "normal") in statuses:
        return True
    for subentry in entry.get("reg", {}).values():
        if subentry.get("status", entry.get("status", "normal")) in statuses:
            return True
    return False


def apply_initial_state(lib, ctx, case):
    lib.cpu8086_test_clear(ctx)
    regs = CpuRegs()
    initial_regs = case["initial"]["regs"]
    for name in REG_NAMES:
        setattr(regs, name, initial_regs[name] & 0xFFFF)
    lib.cpu8086_test_set_regs(ctx, ctypes.byref(regs))
    for addr, value in case["initial"]["ram"]:
        lib.cpu8086_test_set_mem8(ctx, addr, value)


def collect_regs(lib, ctx):
    regs = CpuRegs()
    lib.cpu8086_test_get_regs(ctx, ctypes.byref(regs))
    return {name: getattr(regs, name) for name in REG_NAMES}


def format_case_id(path, case):
    case_num = case.get("idx", case.get("test_num", "?"))
    return f"{path.name}#{case_num}:{case['name']}"


def compare_case(lib, ctx, metadata, opcode_name, path, case):
    apply_initial_state(lib, ctx, case)
    ok = lib.cpu8086_test_step(ctx)
    if not ok:
        return {
            "kind": "execution",
            "case_id": format_case_id(path, case),
            "message": "cpu8086_step returned failure",
        }

    regs = collect_regs(lib, ctx)
    final_regs = case["final"].get("regs", {})
    mask = flags_mask_for(metadata, opcode_name)

    for name, expected in final_regs.items():
        actual = regs[name]
        if name == "flags":
            actual &= mask
            expected &= mask
        if actual != expected:
            return {
                "kind": "reg",
                "case_id": format_case_id(path, case),
                "message": f"register {name} expected {expected:04x} got {actual:04x}",
            }

    divide_exception = (
        opcode_name.upper() in {"F6.6", "F6.7", "F7.6", "F7.7", "D4"}
        and regs["cs"] == 0
        and regs["ip"] == 0x0400
    )

    if divide_exception:
        return None

    for addr, expected in case["final"].get("ram", []):
        actual = lib.cpu8086_test_get_mem8(ctx, addr)
        if actual != expected:
            return {
                "kind": "mem",
                "case_id": format_case_id(path, case),
                "message": f"memory[{addr:05x}] expected {expected:02x} got {actual:02x}",
            }

    return None


def iter_cases(path):
    with gzip.open(path, "rt") as f:
        return json.load(f)


def choose_files(args, metadata):
    if args.file:
        return [Path(args.file)]
    statuses = {status.strip() for status in args.statuses.split(",") if status.strip()}
    files = sorted(JSON_ROOT.glob("*.json.gz"))
    files = [p for p in files if file_matches_status(metadata, opcode_name_from_path(p), statuses)]
    if args.opcode:
        prefix = args.opcode.upper()
        files = [p for p in files if opcode_name_from_path(p).upper() == prefix]
    if args.limit_files:
        files = files[: args.limit_files]
    return files


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--opcode")
    parser.add_argument("--file")
    parser.add_argument("--statuses", default="normal")
    parser.add_argument("--limit-files", type=int, default=0)
    parser.add_argument("--limit-cases", type=int, default=0)
    parser.add_argument("--stop-after-failures", type=int, default=20)
    args = parser.parse_args()

    if not METADATA_PATH.exists():
        print(
            f"missing dataset metadata at {METADATA_PATH} "
            f"(set SINGLESTEP_8086_ROOT if the dataset is elsewhere)",
            file=sys.stderr,
        )
        return 2

    metadata = json.loads(METADATA_PATH.read_text())
    temp_dir = tempfile.TemporaryDirectory(prefix="isbc8612-cpu-test-")
    lib_path = Path(temp_dir.name) / "libcpu8086_test.so"
    lib = load_lib(lib_path)
    ctx = lib.cpu8086_test_create()
    if not ctx:
        print("failed to create cpu test context", file=sys.stderr)
        temp_dir.cleanup()
        return 2

    files = choose_files(args, metadata)
    if not files:
        print("no test files matched", file=sys.stderr)
        lib.cpu8086_test_destroy(ctx)
        return 2

    failures = []
    total_cases = 0

    try:
        for path in files:
            opcode_name = opcode_name_from_path(path)
            cases = iter_cases(path)
            if args.limit_cases:
                cases = cases[: args.limit_cases]
            for case in cases:
                total_cases += 1
                failure = compare_case(lib, ctx, metadata, opcode_name, path, case)
                if failure:
                    failures.append(failure)
                    print(f"{failure['case_id']}: {failure['message']}")
                    if len(failures) >= args.stop_after_failures:
                        break
            if len(failures) >= args.stop_after_failures:
                break
    finally:
        lib.cpu8086_test_destroy(ctx)
        temp_dir.cleanup()

    passed = total_cases - len(failures)
    print(f"checked {total_cases} cases, passed {passed}, failed {len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
