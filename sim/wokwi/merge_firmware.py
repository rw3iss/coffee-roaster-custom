# PlatformIO extra script (firmware/platformio.ini, env:wokwi). After each build it writes
# .pio/build/wokwi/firmware.wokwi.bin: bootloader + partition table + app (the images `upload` writes) + the
# LittleFS image from `pio run -e wokwi -t buildfs`. With the file system in the image, the firmware mounts it at
# once; without it, the first boot formats 8 MB of simulated flash, which takes minutes in Wokwi.
Import("env")
import csv
from os.path import isfile, join


def fs_offset(env):
    table = env.subst(env.GetProjectOption("board_build.partitions"))
    with open(join(env.subst("$PROJECT_DIR"), table)) as f:
        for row in csv.reader(line for line in f if not line.lstrip().startswith("#")):
            if len(row) >= 4 and row[2].strip() in ("spiffs", "littlefs"):
                return row[3].strip()
    return None


def merge_firmware(source, target, env):
    board = env.BoardConfig()
    build_dir = env.subst("$BUILD_DIR")
    merged = join(build_dir, "firmware.wokwi.bin")
    esptool = join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
    images = [(offset, env.subst(path)) for offset, path in env.get("FLASH_EXTRA_IMAGES", [])]
    images.append((env.subst("$ESP32_APP_OFFSET"), str(target[0])))
    fs_image, offset = join(build_dir, "littlefs.bin"), fs_offset(env)
    if offset and isfile(fs_image):
        images.append((offset, fs_image))
    else:
        print("wokwi: no littlefs.bin yet; run `pio run -e wokwi -t buildfs` once, then build again")
    cmd = ['"$PYTHONEXE"', '"%s"' % esptool, "--chip", board.get("build.mcu", "esp32s3"), "merge-bin",
           "-o", '"%s"' % merged, "--flash-mode", "dio",
           "--flash-size", env.GetProjectOption("board_upload.flash_size", "16MB")]
    for off, path in images:
        cmd += [off if isinstance(off, str) else hex(off), '"%s"' % path]
    env.Execute(env.VerboseAction(" ".join(cmd), "Merging the Wokwi flash image %s" % merged))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_firmware)
