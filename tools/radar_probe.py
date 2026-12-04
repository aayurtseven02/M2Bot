# radar_probe.py - SADECE OKUMA yapar; oyuna ve bota mudahale etmez.
# Amac: hangi vtable (sinif) + hangi koordinat ofseti gercekten HAREKET EDEN
# gercek varlik veriyor? Cikti, C++ tarafindaki duzeltmenin dayanagi olacak.
#
# Kullanim:  python C:\GMB\radar_probe.py

import ctypes as c
import struct
import subprocess
import time

TARGET = "metin2client.bin"
MAX_PER_CLASS = 4000


class MODULEENTRY32W(c.Structure):
    _fields_ = [
        ("dwSize", c.c_ulong), ("th32ModuleID", c.c_ulong),
        ("th32ProcessID", c.c_ulong), ("GlblcntUsage", c.c_ulong),
        ("ProccntUsage", c.c_ulong), ("modBaseAddr", c.c_void_p),
        ("modBaseSize", c.c_ulong), ("hModule", c.c_void_p),
        ("szModule", c.c_wchar * 256), ("szExePath", c.c_wchar * 260),
    ]


class MBI(c.Structure):
    _fields_ = [
        ("BaseAddress", c.c_void_p), ("AllocationBase", c.c_void_p),
        ("AllocationProtect", c.c_ulong), ("RegionSize", c.c_size_t),
        ("State", c.c_ulong), ("Protect", c.c_ulong), ("Type", c.c_ulong),
    ]


k = c.windll.kernel32
k.OpenProcess.restype = c.c_void_p
k.CreateToolhelp32Snapshot.restype = c.c_void_p
k.Module32FirstW.argtypes = [c.c_void_p, c.POINTER(MODULEENTRY32W)]
k.ReadProcessMemory.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
k.VirtualQueryEx.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_size_t]
k.VirtualQueryEx.restype = c.c_size_t


def find_pid():
    out = subprocess.check_output(
        ["tasklist", "/FI", "IMAGENAME eq " + TARGET, "/FO", "CSV"], text=True)
    for line in out.splitlines()[1:]:
        parts = [p.strip('"') for p in line.split(",")]
        if len(parts) >= 2 and parts[1].isdigit():
            return int(parts[1])
    return None


pid = find_pid()
if not pid:
    raise SystemExit("metin2client.bin calismiyor. Oyunu ac.")

h = k.OpenProcess(0x10 | 0x400, 0, pid)
if not h:
    raise SystemExit("Surec acilamadi. PowerShell'i Yonetici olarak calistir.")

snap_handle = k.CreateToolhelp32Snapshot(0x18, pid)
me = MODULEENTRY32W()
me.dwSize = c.sizeof(me)
k.Module32FirstW(snap_handle, c.byref(me))
base = int(me.modBaseAddr or 0)
k.CloseHandle(snap_handle)

print(f"PID={pid}  modul_tabani=0x{base:08X}")


def rd(addr, n):
    buf = c.create_string_buffer(n)
    got = c.c_size_t(0)
    if not k.ReadProcessMemory(h, c.c_void_p(addr), buf, n, c.byref(got)):
        return b""
    return buf.raw[:got.value]


def rf(addr):
    b = rd(addr, 4)
    return struct.unpack("<f", b)[0] if len(b) == 4 else None


def ru32(addr):
    b = rd(addr, 4)
    return struct.unpack("<I", b)[0] if len(b) == 4 else 0


# Sabit (statik) oyuncu zinciri: base + 0x7E9FB0 -> X/Y/Z = +0xF4/+0xF8/+0xFC
pos_obj = ru32(base + 0x7E9FB0)
px = rf(pos_obj + 0xF4) if pos_obj else None
py = rf(pos_obj + 0xF8) if pos_obj else None
print(f"player_obj=0x{pos_obj:08X}  player=({px}, {py})")

CLASSES = [
    ("E94C", 0x60E94C, 0x04),
    ("A348", 0x60A348, 0x04),
    ("518C", 0x60518C, 0x78),
    ("3D60", 0x603D60, 0x180),
    ("C054", 0x60C054, 0x240),
    ("PLAYER", 0x5FCDB0, 0xF4),
]

wanted = {}
for name, rva, coff in CLASSES:
    wanted.setdefault(base + rva, []).append((name, coff))

hits = []
counts = {}
budget = 512 * 1024 * 1024
cur = 0x10000
mbi = MBI()

while cur < 0x7FFE0000 and budget > 0:
    if not k.VirtualQueryEx(h, c.c_void_p(cur), c.byref(mbi), c.sizeof(mbi)):
        break
    rbase = int(mbi.BaseAddress or 0)
    rsize = int(mbi.RegionSize or 0)
    if rsize <= 0:
        break
    rend = rbase + rsize
    if rend <= cur:
        break
    prot = mbi.Protect & 0xFF
    writable = (mbi.State == 0x1000 and prot in (0x04, 0x08, 0x40, 0x80)
                and not (mbi.Protect & 0x100))
    if writable and 4096 <= rsize <= 128 * 1024 * 1024:
        avail = min(rend - cur, budget)
        off = 0
        while off < avail:
            want = min(1024 * 1024, avail - off)
            raw = rd(cur + off, want)
            if raw:
                for i in range(0, len(raw) - 3, 4):
                    v = struct.unpack_from("<I", raw, i)[0]
                    if v in wanted:
                        obj = cur + off + i
                        for name, coff in wanted[v]:
                            if counts.get(name, 0) >= MAX_PER_CLASS:
                                continue
                            hits.append((name, coff, obj))
                            counts[name] = counts.get(name, 0) + 1
            off += 1024 * 1024
        budget -= avail
    cur = rend

print("\n--- vtable eslesmesi ---")
for name, rva, coff in CLASSES:
    print(f"  {name:7} rva=0x{rva:06X} +0x{coff:03X} -> {counts.get(name, 0)} adet")


def coords(obj, coff):
    x = rf(obj + coff)
    y = rf(obj + coff + 4)
    z = rf(obj + coff + 8)
    if x is None or y is None or z is None:
        return None
    for v in (x, y, z):
        if v != v or abs(v) > 1000000.0:
            return None
    if x == 0.0 and y == 0.0:
        return None
    return (x, y, z)


before = {}
for name, coff, obj in hits:
    p = coords(obj, coff)
    if p:
        before[(name, obj)] = (coff, p)

print("\n--- gecerli koordinat (t=0) ---")
for name, rva, coff in CLASSES:
    n = sum(1 for (nm, _o) in before if nm == name)
    print(f"  {name:7} -> {n}")

print("\n2 saniye bekleniyor (hareket testi)...")
time.sleep(2.0)

stats = {}
rows = []
for (name, obj), (coff, p0) in before.items():
    p1 = coords(obj, coff)
    if not p1:
        continue
    delta = abs(p1[0] - p0[0]) + abs(p1[1] - p0[1])
    st = stats.setdefault(name, [0, 0])
    st[0] += 1
    if delta > 0.5:
        st[1] += 1
    if px is not None and py is not None:
        dist = ((p1[0] - px) ** 2 + (p1[1] - py) ** 2) ** 0.5
    else:
        dist = -1.0
    rows.append((dist, name, coff, obj, p1, delta))

print("\n--- HAREKET TESTI (gecerli / hareketli) ---")
for name, rva, coff in CLASSES:
    st = stats.get(name, [0, 0])
    print(f"  {name:7} +0x{coff:03X} : {st[0]:5} gecerli / {st[1]:5} hareketli")

rows.sort(key=lambda r: r[0] if r[0] >= 0 else 1e12)
print("\n--- oyuncuya en yakin 12 aday (t=2) ---")
for dist, name, coff, obj, p, delta in rows[:12]:
    raw_name = rd(obj + 0x9B8, 32)
    txt = "".join(chr(b) for b in raw_name if 0x20 <= b <= 0x7E)
    print(f"  {name:7} +0x{coff:03X} 0x{obj:08X} x={p[0]:9.1f} y={p[1]:9.1f} "
          f"z={p[2]:8.1f} d={dist:7.0f} hareket={delta:6.1f} ad='{txt}'")

print("\nBITTI")
