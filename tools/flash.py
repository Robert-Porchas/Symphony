"""Check or install an extracted Symphony release with ESP-IDF's esptool 4.x."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def check():
    manifest = json.loads((HERE / "manifest.json").read_text())
    for name, expected in manifest["sha256"].items():
        if hashlib.sha256((HERE / name).read_bytes()).hexdigest() != expected:
            raise SystemExit(f"Checksum mismatch: {name}")
    print(f"Verified Symphony {manifest['version']} / {manifest['profile']} / ESP32-P4 v1.x")
    return manifest["profile"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["check", "probe", "backup", "install", "update"])
    parser.add_argument("--port", help="COM3 or /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=460800)
    parser.add_argument("--pcb", choices=["v11", "v12", "v20"], help="v12 includes PCB V1.3")
    parser.add_argument("--file", type=Path, help="new full-flash backup path")
    args = parser.parse_args()
    if args.action in ("check", "install", "update"):
        profile = check()
        if args.action == "check":
            return
        if args.pcb != profile:
            parser.error("Confirm the PCB with --pcb matching this release")
    if not args.port:
        parser.error("--port required")

    def tool(*command, capture=False):
        result = subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32p4",
                                 "--port", args.port, "--baud", str(args.baud), *command],
                                cwd=HERE, text=True, stdout=subprocess.PIPE if capture else None,
                                check=True)
        if capture:
            print(result.stdout)
        return result.stdout

    flash = tool("--no-stub", "flash_id", capture=True)
    security = tool("--no-stub", "get_security_info", capture=True)
    if args.action == "probe":
        return
    if ("Secure Boot: Disabled" not in security or "Flash Encryption: Disabled" not in security
            or "Detected flash size: 16MB" not in flash):
        raise SystemExit("Expected unlocked 16 MB device. Stop and inspect the probe.")
    if args.action == "backup":
        if not args.file:
            parser.error("Specify --file with a new backup filename")
        path = args.file.resolve()
        digest = Path(str(path) + ".sha256")
        if path.exists() or digest.exists():
            raise SystemExit("Choose a new backup filename")
        tool("read_flash", "0", "0x1000000", str(path))
        if path.stat().st_size != 0x1000000:
            raise SystemExit("Incomplete backup")
        tool("verify_flash", "0", str(path))
        digest.write_text(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n")
        print(f"Verified backup: {path}")
        return
    if not re.search(r"ESP32-P4 .*revision v1\.", flash):
        raise SystemExit("Wrong or unknown chip revision. This package requires P4 v1.x.")
    command = ["@flash_args"] if args.action == "install" else ["0x10000", "symphony.bin"]
    tool("write_flash", *command)


if __name__ == "__main__":
    main()
