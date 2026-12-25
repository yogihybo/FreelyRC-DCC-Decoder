"""Build both firmware images: python build.py
Finds arm-none-eabi-gcc on PATH or under ~/arm-gnu-toolchain."""
import glob, os, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.dirname(os.path.abspath(__file__)))
gcc = shutil.which("arm-none-eabi-gcc") or next(
    iter(glob.glob(os.path.expanduser("~/arm-gnu-toolchain/**/bin/arm-none-eabi-gcc.exe"), recursive=True)), None)
if not gcc:
    sys.exit("arm-none-eabi-gcc not found")
tool = lambda n: os.path.join(os.path.dirname(gcc), "arm-none-eabi-" + n)

CPU = ["-mcpu=cortex-m4", "-mthumb"]
FLAGS = CPU + ["-std=gnu11", "-O2", "-g", "-ffunction-sections", "-fdata-sections", "-DAT32F421K8U7",
               "-DUSE_STDPERIPH_DRIVER", "-isystem", "vendor/at32f421", "-ffreestanding"]
LINK = CPU + ["-nostartfiles", "--specs=nano.specs", "--specs=nosys.specs", "-Wl,--gc-sections",
              "-Wl,--no-warn-rwx-segments", "-Ttarget/link.ld"]
OURS = glob.glob("core/*.c") + ["target/main.c"]
VENDOR = glob.glob("vendor/at32f421/*.[cs]")


def check(hexfile):
    """Refuse to hand out an image the AM32 bootloader would reject."""
    mem, base = {}, 0
    for line in open(hexfile):
        r = bytes.fromhex(line[1:])
        n, addr, kind = r[0], r[1] << 8 | r[2], r[3]
        if kind == 4:
            base = (r[4] << 8 | r[5]) << 16
        elif kind == 0:
            for i in range(n):
                mem[base + addr + i] = r[4 + i]
    word = lambda a: struct.unpack("<I", bytes(mem[a + i] for i in range(4)))[0]
    sp, entry = word(0x08001000), word(0x08001004)
    assert sp == 0x20003C00 and entry & 1 and 0x08001000 <= entry < 0x08007000, (hex(sp), hex(entry))
    assert min(mem) == 0x08001000, "touches the bootloader"
    assert not any(0x08007000 <= a < 0x08007BE0 or a >= 0x08007C00 for a in mem), "touches CVs or AM32 settings"
    name = bytes(mem[0x08007BE0 + i] for i in range(32)).rstrip(b"\0").decode()
    print(f"  ok: name {name}, {sum(a < 0x08007000 for a in mem)} bytes of 24576")


def compile_one(job):
    rev, src, obj = job
    warn = ["-Wall", "-Wextra", "-Werror"] if src in OURS else ["-w"]
    subprocess.run([gcc, *FLAGS, *warn, f"-DFREELYRC_{rev}", "-c", src, "-o", obj], check=True)


images = {rev: f"build/freelyrc_{rev.lower()}_dcc" for rev in ("V1", "V2")}
jobs = []
for rev, out in images.items():
    os.makedirs(out + "_obj", exist_ok=True)
    jobs += [(rev, src, f"{out}_obj/{os.path.basename(src)}.o") for src in OURS + VENDOR]
with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
    list(pool.map(compile_one, jobs))

for rev, out in images.items():
    print(out + ".hex")
    subprocess.run([gcc, *LINK, *(o for r, _, o in jobs if r == rev), "-o", out + ".elf"], check=True)
    subprocess.run([tool("objcopy"), "-O", "ihex", out + ".elf", out + ".hex"], check=True)
    check(out + ".hex")
