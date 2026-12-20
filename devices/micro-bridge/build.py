"""Linux x86-64 release build. Run inside a clean tools directory after fetch.py."""

from pathlib import Path as P
import os, sys, subprocess as sp, concurrent.futures

esp = P("esp32-2.0.17")
sdk = esp / "tools/sdk/esp32s3"
out = P("obj")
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
        sdk / "qio_qspi/include",
        esp / "variants/XIAO_ESP32S3",
        P("ArduinoJson-6.21.5/src"),
        root.parents[1] / "include",
        root / "src",
    ]
]
inc += '-Os -DESP32 -DCORE_DEBUG_LEVEL=0 -DF_CPU=240000000L -DARDUINO=10819 -DARDUINO_XIAO_ESP32S3 -DARDUINO_ARCH_ESP32 -DARDUINO_BOARD="XIAO_ESP32S3" -DARDUINO_VARIANT="XIAO_ESP32S3" -DARDUINO_PARTITION_default_8MB -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1 -DARDUINO_USB_MSC_ON_BOOT=0 -DARDUINO_USB_DFU_ON_BOOT=0'.split()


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
run([cc + "ar", "rcs", "obj/core.a"] + objs)
print(len(objs), "objects", flush=True)

main = compile(root / "src/main.cpp")
run(
    [cc + "g++"]
    + ["-L" + str(sdk / k) for k in ("lib", "ld", "qio_qspi")]
    + [x for x in flags("c.elf.flags") if x != "-Wl,--cref"]
    + ["-Wl,--start-group", main, "obj/core.a"]
    + flags("c.elf.libs")
    + ["-Wl,--end-group", "-Wl,-EL", "-o", "obj/micro.elf"]
)

base = [sys.executable, "-m", "esptool", "--chip", "esp32s3"]
par = ["--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", "8MB"]
run(
    base
    + ["elf2image"]
    + par
    + ["-o", "obj/boot.bin", sdk / "bin/bootloader_qio_80m.elf"]
)
run(
    base
    + ["elf2image"]
    + par
    + ["--elf-sha256-offset", "0xb0", "-o", "obj/app.bin", "obj/micro.elf"]
)
run(
    [
        sys.executable,
        esp / "tools/gen_esp32part.py",
        esp / "tools/partitions/default_8MB.csv",
        "obj/part.bin",
    ]
)
run(
    base
    + ["merge_bin"]
    + par
    + [
        "-o",
        "obj/Micro.bin",
        "0",
        "obj/boot.bin",
        "0x8000",
        "obj/part.bin",
        "0xe000",
        esp / "tools/partitions/boot_app0.bin",
        "0x10000",
        "obj/app.bin",
    ]
)
