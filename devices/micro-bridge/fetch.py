"""Download pinned build dependencies into a new, empty directory."""

import subprocess, hashlib, concurrent.futures

files = {
    "board.zip": {
        "url": "https://github.com/espressif/arduino-esp32/releases/download/2.0.17/esp32-2.0.17.zip",
        "checksum": "SHA-256:1f8658d4b18a8001ce782142ad08164af2991d70b83a147c3437a6ee30a9b225",
    },
    "gcc.tar.gz": {
        "url": "https://github.com/espressif/crosstool-NG/releases/download/esp-2021r2-patch5/xtensa-esp32s3-elf-gcc8_4_0-esp-2021r2-patch5-linux-amd64.tar.gz",
        "checksum": "SHA-256:8aa17a6adf01efa5b1628c8ac578063a44d26ae9581d39486b92223a41ef262f",
    },
    "ble.zip": {
        "url": "https://codeload.github.com/h2zero/NimBLE-Arduino/zip/refs/tags/1.4.3",
        "checksum": "SHA-256:0f9770c49a49b5cf00e492124893f78baa4bf60f109ad1c34bef6bbc2c8c2cd7",
    },
    "json.zip": {
        "url": "https://codeload.github.com/bblanchon/ArduinoJson/zip/refs/tags/v6.21.5",
        "checksum": "SHA-256:4593d22d83a0c687ec5ab60f5ffbb80c2145f6e739983b38ee59da85df5467df",
    },
}


def dl(n):
    f, d = n
    print(f, "start", flush=True)
    rc = subprocess.call(["curl", "--retry", "2", "-fsSL", d["url"], "-o", f])
    if rc:
        raise RuntimeError(f)
    if d["checksum"].split(":")[-1] != hashlib.sha256(open(f, "rb").read()).hexdigest():
        raise ValueError(f)
    print(f, "ready", flush=True)
    if f == "gcc.tar.gz":
        subprocess.check_call(["tar", "xf", f])
    elif f == "board.zip":
        subprocess.check_call(
            [
                "unzip",
                "-q",
                f,
                "esp32-2.0.17/*",
                "-x",
                "*/tools/sdk/esp32/*",
                "*/tools/sdk/esp32s2/*",
                "*/tools/sdk/esp32c3/*",
            ]
        )
    else:
        subprocess.check_call(["unzip", "-q", f])


with concurrent.futures.ThreadPoolExecutor(4) as e:
    list(e.map(dl, files.items()))
