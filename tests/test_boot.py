import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
EMU = ROOT / "isbc86_12"


def run(args, input_text=None):
    return subprocess.run(
        [str(EMU), *args],
        cwd=ROOT,
        input=input_text,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=True,
        text=True,
    )


def main():
    boot = run(["--max-instructions", "12000000"])
    if "A>" not in boot.stdout:
        raise SystemExit("boot test failed: prompt not found")
    if "CP/M-86 Version 1.1" not in boot.stdout:
        raise SystemExit("boot test failed: disk loader banner not found")

    script = ROOT / "tests" / "dir.in"
    script.write_text("\rDIR\r", encoding="ascii")
    listing = run(["--console-input", str(script), "--max-instructions", "12000000"])
    if "A: CPM      SYS" not in listing.stdout:
        raise SystemExit("DIR test failed: CPM.SYS not listed")
    if "A>" not in listing.stdout:
        raise SystemExit("DIR test failed: prompt not restored")

    dbg_exit = run(["--max-instructions", "12000000"], input_text="\x05e\n")
    if "debug>" not in dbg_exit.stderr or "[debug] AX=" not in dbg_exit.stderr:
        raise SystemExit("debug exit test failed: debugger prompt/registers not shown")

    dbg_step = run(["--max-instructions", "12000000"], input_text="\x05s\ne\n")
    if dbg_step.stderr.count("debug>") < 2:
        raise SystemExit("debug step test failed: single-step did not re-enter debugger")

    dbg_go = run(["--max-instructions", "12000000"], input_text="\x05g\n\x05e\n")
    if dbg_go.stderr.count("debug>") < 2:
        raise SystemExit("debug go test failed: go did not allow a later break")


if __name__ == "__main__":
    main()
