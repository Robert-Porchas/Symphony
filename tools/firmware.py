"""Clean ESP-IDF cross-build and package. Run from an activated IDF terminal."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def package(source, output, profile):
    build = source / "build"
    config = json.loads((build / "config/sdkconfig.json").read_text())
    info = json.loads((build / "project_description.json").read_text())
    args = json.loads((build / "flasher_args.json").read_text())
    # QIO is enabled by the second-stage bootloader. The ROM header uses DIO.
    expected = {
        "IDF_TARGET": "esp32p4", "ESP32P4_SELECTS_REV_LESS_V3": True,
        "ESP32P4_REV_MIN_FULL": 100, "ESP_DEFAULT_CPU_FREQ_MHZ": 360,
        "ESP32P4_REV_MAX_FULL": 199, "ESPTOOLPY_FLASHSIZE": "16MB",
        "ESPTOOLPY_FLASHMODE": "dio", "ESPTOOLPY_FLASHFREQ": "80m",
        "ESPTOOLPY_FLASHMODE_QIO" if profile == "v11" else "ESPTOOLPY_FLASHMODE_DIO": True,
        "SPIRAM_MODE_HEX": True, "SPIRAM_BOOT_INIT": True,
        "SPIRAM_SPEED": 200 if profile == "v11" else 80,
        "ESP_CONSOLE_UART_BAUDRATE": 115200, "ESP_CONSOLE_UART_NUM": 0,
        "SECURE_BOOT": False, "SECURE_FLASH_ENC_ENABLED": False,
        "PARTITION_TABLE_SINGLE_APP": True, "SYMPHONY_SYNTHETIC_AUDIO": False,
        "SYMPHONY_BOARD_CROWPANEL_" + profile.upper(): True,
    }
    for key, value in expected.items():
        if config.get(key) != value:
            raise SystemExit(f"Unexpected {key}: {config.get(key)} (expected {value})")
    if info["git_revision"] != "v5.5.4":
        raise SystemExit("Activate ESP-IDF v5.5.4")
    if args["flash_files"] != {"0x2000": "bootloader/bootloader.bin",
                               "0x8000": "partition_table/partition-table.bin",
                               "0x10000": "symphony.bin"}:
        raise SystemExit("Review changed flash layout before packaging")
    for name in ("bootloader/bootloader.bin", "symphony.bin"):
        # ESP-IDF esp_image_header_t: chip ID, legacy byte, full min/max revisions.
        with (build / name).open("rb") as image:
            header = image.read(24)
        if (len(header) != 24 or header[0] != 0xE9
                or struct.unpack_from("<HxHH", header, 12) != (18, 100, 199)):
            raise SystemExit(f"Unexpected ESP32-P4 silicon range or invalid header in {name}")
    if (build / "symphony.bin").stat().st_size > 0x100000:
        raise SystemExit("Application exceeds factory partition")
    files = {name: build / name for name in [*args["flash_files"].values(),
                                             "flash_args", "flasher_args.json"]}
    files.update({"flash.py": ROOT / "tools/flash.py", "README.md": ROOT / "README.md",
                  "dependencies.lock": source / "dependencies.lock", "sdkconfig": source / "sdkconfig"})
    for path in (ROOT / "docs").glob("*.md"):
        files["docs/" + path.name] = path
    files["ESP-IDF-LICENSE"] = Path(os.environ["IDF_PATH"]) / "LICENSE"
    for path in (source / "managed_components").glob("*/LICENSE*"):
        if path.is_file():
            files["licenses/" + path.parent.name + "/" + path.name] = path
    manifest = {"profile": profile, "version": info["project_version"],
                "idf": info["git_revision"], "sha256": {
                    name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}}
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as bundle:
        for name, path in files.items():
            bundle.write(path, name)
        bundle.writestr("manifest.json", json.dumps(manifest, indent=2))
    print(f"Package: {output}\nBuild and ELF: {build}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=["v11", "v12", "v20"])
    profile = parser.parse_args().profile
    if not os.environ.get("IDF_PATH"):
        raise SystemExit("Activate ESP-IDF v5.5.4 first")
    idf = Path(os.environ["IDF_PATH"]) / "tools/idf.py"
    out = ROOT / "build-deploy"
    out.mkdir(exist_ok=True)
    # Isolate sdkconfig, build products and managed components on every invocation.
    stage = Path(tempfile.mkdtemp(prefix=profile + "-", dir=out))
    for folder in ("main", "core", "components"):
        shutil.copytree(ROOT / folder, stage / folder)
    for name in ("CMakeLists.txt", "sdkconfig.defaults", "dependencies.lock"):
        shutil.copy2(ROOT / name, stage / name)
    defaults = stage / "sdkconfig.defaults"
    settings = defaults.read_text().splitlines()
    if profile != "v11":
        # Preserve the conservative memory settings of the other profiles.
        settings = [line for line in settings if not line.startswith(
            ("CONFIG_SPIRAM_SPEED_", "CONFIG_ESPTOOLPY_FLASHMODE_"))]
        settings.extend(["CONFIG_SPIRAM_SPEED_80M=y", "CONFIG_ESPTOOLPY_FLASHMODE_DIO=y"])
    settings.append(f"CONFIG_SYMPHONY_BOARD_CROWPANEL_{profile.upper()}=y")
    defaults.write_text("\n".join(settings) + "\n")
    version = subprocess.check_output(["git", "describe", "--always", "--dirty"],
                                      cwd=ROOT, text=True).strip()
    subprocess.run([sys.executable, str(idf), "-DIDF_TARGET=esp32p4",
                    "-DPROJECT_VER=" + version, "build"], cwd=stage, check=True)
    if (stage / "dependencies.lock").read_text() != (ROOT / "dependencies.lock").read_text():
        raise SystemExit("Dependency lock changed during clean build. Review before packaging.")
    package(stage, out / f"symphony-{profile}-p4-rev1-{version}.zip", profile)


if __name__ == "__main__":
    main()
