"""Linux x86-64 release build. Run inside a clean tools directory after fetch.py."""

from pathlib import Path as P
import argparse, sys, subprocess as sp, concurrent.futures

esp = P("esp32-2.0.17")
sdk = esp / "tools/sdk/esp32s3"
cli = argparse.ArgumentParser()
cli.add_argument("--universal", action="store_true", help="Build all generic S3 capacities")
universal = cli.parse_args().universal
variant = "esp32s3" if universal else "XIAO_ESP32S3"
boot = "dio" if universal else "qio"
memory = boot + "_qspi"
out = P("obj-universal" if universal else "obj")
out.mkdir(exist_ok=True)
root = P(__file__).resolve().parent
cc = "xtensa-esp32s3-elf/bin/xtensa-esp32s3-elf-"
props = dict(
    line.strip().split("=", 1)
    for line in (esp / "platform.txt").read_text().splitlines()
    if "=" in line and not line.startswith("#")
)


def flags(k):
    return [
        (s.strip('"') if s.startswith('"') else s)
        for s in props["compiler." + k + ".esp32s3"]
        .replace("{compiler.sdk.path}", str(sdk))
        .split()
    ]


libs = [esp / "cores/esp32", P("NimBLE-Arduino-1.4.3/src")] + [
    esp / "libraries" / k / "src"
    for k in ("FS", "WiFi", "WebServer", "Preferences", "ESPmDNS")
]
inc = flags("cpreprocessor.flags") + [
    "-I" + str(s)
    for s in libs
    + [
        sdk / memory / "include",
        esp / "variants" / variant,
        P("ArduinoJson-6.21.5/src"),
        root.parents[1] / "include",
        root / "src",
    ]
]
inc += "-Os -DESP32 -DCORE_DEBUG_LEVEL=0 -DF_CPU=240000000L -DARDUINO=10819 -DARDUINO_ARCH_ESP32 -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1 -DARDUINO_USB_MSC_ON_BOOT=0 -DARDUINO_USB_DFU_ON_BOOT=0".split()
inc += [f'-DARDUINO_BOARD="{variant}"', f'-DARDUINO_VARIANT="{variant}"']
inc += (["-DNX_UNIVERSAL=1", "-DARDUINO_ESP32S3_DEV"] if universal
        else ["-DARDUINO_XIAO_ESP32S3", "-DARDUINO_PARTITION_default_8MB"])


def run(a):
    sp.run(list(map(str, a)), check=True)


def compile(f):
    o = out / (str(f).replace("/", "_") + ".o")
    if not o.exists() or root in f.parents:
        k = f.suffix[1:]
        cmd = cc + ("g++" if k == "cpp" else "gcc")
        run(
            [cmd]
            + inc
            + flags(k + ".flags")
            + (["-std=gnu++17"] if k == "cpp" else [])
            + [f, "-o", o]
        )
    return str(o)


files = [f for p in libs for f in p.rglob("*") if f.suffix in (".cpp", ".c", ".S")]
with concurrent.futures.ThreadPoolExecutor(5) as pool:
    objs = list(pool.map(compile, files))
run([cc + "ar", "rcs", out / "core.a"] + objs)
print(len(objs), "objects", flush=True)

main = compile(root / "src/main.cpp")
run(
    [cc + "g++"]
    + ["-L" + str(sdk / k) for k in ("lib", "ld", memory)]
    + [x for x in flags("c.elf.flags") if x != "-Wl,--cref"]
    + ["-Wl,--start-group", main, out / "core.a"]
    + flags("c.elf.libs")
    + ["-Wl,--end-group", "-Wl,-EL", "-o", out / "micro.elf"]
)

base = [sys.executable, "-m", "esptool", "--chip", "esp32s3"]
# Use one executable with matching header, bootloader and partition map per capacity.
for mb in ([4, 8, 16] if universal else [8]):
    folder = out / str(mb) if universal else out
    folder.mkdir(exist_ok=True)
    name = f"Universal-{mb}MB" if universal else "Micro"
    layout = "default.csv" if mb == 4 else f"default_{mb}MB.csv"
    par = ["--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", f"{mb}MB"]
    run(base + ["elf2image"] + par + ["-o", folder / "boot.bin", sdk / f"bin/bootloader_{boot}_80m.elf"])
    run(base + ["elf2image"] + par + ["--elf-sha256-offset", "0xb0", "-o", folder / "app.bin", out / "micro.elf"])
    run([sys.executable, esp / "tools/gen_esp32part.py", esp / "tools/partitions" / layout, folder / "part.bin"])
    part = (folder / "part.bin").read_bytes()
    app = (folder / "app.bin").read_bytes()
    entries = [part[i:i+32] for i in range(0, len(part), 32) if part[i:i+2] == bytes.fromhex("aa50")]
    spans = [(int.from_bytes(e[4:8], "little"), int.from_bytes(e[8:12], "little")) for e in entries]
    fits = any(addr == 0x10000 and size >= len(app) for addr, size in spans)
    if not fits or max(addr + size for addr, size in spans) != mb * 1048576:
        raise ValueError("Partition layout or application size mismatch")
    run(base + ["merge_bin"] + par + [
        "-o", out / (name + ".bin"), "0", folder / "boot.bin", "0x8000", folder / "part.bin",
        "0xe000", esp / "tools/partitions/boot_app0.bin", "0x10000", folder / "app.bin"
    ])
