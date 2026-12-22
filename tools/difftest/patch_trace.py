#!/usr/bin/env python3
"""Draw trace for the sandbox copy of ShadowFlare.exe (never the real folder).  Usage: patch_trace.py EXE

The CRT `rand()` of the exe (0x467c6e) is redirected to a cave in the padding of .text (0x472600) that does what rand
does and, for every call, appends a 16-byte record {caller, frame counter (0x48ce98), the thread's _tiddata, 0} to a
ring in a new zero-initialised section `.dbg` (0x492000: dword count at +0, records from +0x10, 0x80000 of them; the
count keeps counting past the end). tickrun.py copies the records out of the process (TICKRUN_TRACE) and trace.py
turns them into per-tick draw counts and per-caller counts. The counter is read at the moment of the draw, so there
is no race with the tick as in the older holdrand poll. Idempotent; checks the original bytes.
"""
import struct, sys

path = sys.argv[1]
d = bytearray(open(path, "rb").read())
BASE, TEXT_VA, TEXT_RAW = 0x400000, 0x401000, 0x1000
def off(va): return TEXT_RAW + va - TEXT_VA
RAND, CAVE = 0x467c6e, 0x472600
DBG_VA, DBG_SIZE, LIMIT = 0x492000, 0x900000, 0x7ffff

stub = b"\xe9" + struct.pack("<i", CAVE - (RAND + 5))
orig = b"\xe8\xb0\x14\x00\x00"
def patch_sound():
    """RKC_DSOUND::Play (import slot 0x473210): every use of the slot in .text reads a pointer to a second cave instead,
    which appends {caller, frame, slot, clip, loop, pan, volume, 1} (32 bytes) to a ring at .dbg + 0x880000 (dword count
    at +0, records from +0x20, 0x3bff of them) and jumps to the DLL. The last word is written last (a whole record)."""
    IAT, CAVE2, PTR, RING = 0x473210, 0x472700, 0x4726f0, DBG_VA + 0x880000
    if struct.unpack_from("<I", d, off(PTR))[0] == CAVE2: return False
    if any(d[off(PTR):off(PTR) + 0x90]): sys.exit("patch_trace: no room for the sound cave")
    s = bytearray(b"\x50\x52\xba\x01\x00\x00\x00")               # push eax ; push edx ; mov edx,1
    s += b"\xf0\x0f\xc1\x15" + struct.pack("<I", RING)            # lock xadd [RING],edx
    s += b"\x81\xfa" + struct.pack("<I", 0x3bfe)                    # cmp edx,LIMIT
    j = len(s); s += b"\x77\x00"                                    # ja skip
    s += b"\xc1\xe2\x05\x81\xc2" + struct.pack("<I", RING + 0x20)   # shl edx,5 ; add edx,RING+0x20
    s += b"\x8b\x44\x24\x08\x89\x02"                              # caller
    s += b"\xa1" + struct.pack("<I", 0x48ce98) + b"\x89\x42\x04"   # frame
    for k in range(5): s += b"\x8b\x44\x24" + bytes([0x0c + 4 * k]) + b"\x89\x42" + bytes([8 + 4 * k])   # the five arguments
    s += b"\xc7\x42\x1c\x01\x00\x00\x00"                          # whole
    s[j + 1] = len(s) - (j + 2)
    s += b"\x5a\x58\xff\x25" + struct.pack("<I", IAT)              # pop edx ; pop eax ; jmp [IAT]
    n, a, z = 0, off(TEXT_VA), off(0x472600)
    q = d.find(struct.pack("<I", IAT), a, z)
    while q >= 0:
        if d[q - 2:q] not in (b"\xff\x15", b"\x8b\x35", b"\x8b\x1d", b"\x8b\x3d", b"\x8b\x2d"): sys.exit("patch_trace: odd use of Play")
        struct.pack_into("<I", d, q, PTR); n += 1
        q = d.find(struct.pack("<I", IAT), q + 4, z)
    assert n == 71, n
    d[off(CAVE2):off(CAVE2) + len(s)] = s
    struct.pack_into("<I", d, off(PTR), CAVE2)
    return True

if bytes(d[off(RAND):off(RAND) + 5]) == stub:
    if patch_sound():
        open(path, "wb").write(d); print("patch_trace: patched the sound calls in", path)
    else: print("patch_trace: already patched")
    sys.exit(0)
if bytes(d[off(RAND):off(RAND) + 5]) != orig or any(d[off(CAVE):off(CAVE) + 0x80]):
    sys.exit("patch_trace: not the expected build")

c = bytearray()
def e(b): c.extend(b)
e(b"\xe8" + struct.pack("<i", 0x469123 - (CAVE + 5)))       # call _getptd
e(b"\x8b\x48\x14")                                          # mov ecx,[eax+0x14]
e(b"\x69\xc9\xfd\x43\x03\x00")                              # imul ecx,ecx,0x343fd
e(b"\x81\xc1\xc3\x9e\x26\x00")                              # add ecx,0x269ec3
e(b"\x89\x48\x14")                                          # mov [eax+0x14],ecx
e(b"\x50")                                                  # push eax
e(b"\xba\x01\x00\x00\x00")                                  # mov edx,1
e(b"\xf0\x0f\xc1\x15" + struct.pack("<I", DBG_VA))          # lock xadd [DBG_VA],edx
e(b"\x81\xfa" + struct.pack("<I", LIMIT))                   # cmp edx,LIMIT
jpos = len(c); e(b"\x77\x00")                               # ja skip
e(b"\xc1\xe2\x04")                                          # shl edx,4
e(b"\x81\xc2" + struct.pack("<I", DBG_VA + 0x10))           # add edx,DBG_VA+0x10
e(b"\x8b\x44\x24\x04\x89\x02")                              # mov eax,[esp+4] ; mov [edx],eax   (caller)
e(b"\xa1" + struct.pack("<I", 0x48ce98) + b"\x89\x42\x04")  # mov eax,[0x48ce98] ; mov [edx+4],eax
e(b"\x8b\x04\x24\x89\x42\x08")                              # mov eax,[esp] ; mov [edx+8],eax   (_tiddata)
c[jpos + 1] = len(c) - (jpos + 2)
e(b"\x5a")                                                  # pop edx
e(b"\x89\xc8\xc1\xe8\x10\x25\xff\x7f\x00\x00\xc3")          # mov eax,ecx ; shr eax,16 ; and eax,0x7fff ; ret
d[off(CAVE):off(CAVE) + len(c)] = c
d[off(RAND):off(RAND) + 5] = stub

# new section .dbg
pe = struct.unpack_from("<I", d, 0x3c)[0]
nsec = struct.unpack_from("<H", d, pe + 6)[0]
optsz = struct.unpack_from("<H", d, pe + 20)[0]
opt = pe + 24
sec = opt + optsz + nsec * 40
first_raw = min(struct.unpack_from("<I", d, opt + optsz + i * 40 + 20)[0] for i in range(nsec))
assert sec + 40 <= first_raw and not any(d[sec:sec + 40]), "no room for a section header"
last = opt + optsz + (nsec - 1) * 40
last_end = struct.unpack_from("<I", d, last + 12)[0] + struct.unpack_from("<I", d, last + 8)[0]
va = (last_end + 0xfff) & ~0xfff
assert BASE + va == DBG_VA, hex(va)
d[sec:sec + 40] = b".dbg\0\0\0\0" + struct.pack("<IIIIIIHHI", DBG_SIZE, va, 0, 0, 0, 0, 0, 0, 0xc0000080)
struct.pack_into("<H", d, pe + 6, nsec + 1)
struct.pack_into("<I", d, opt + 56, va + DBG_SIZE)
patch_sound()
open(path, "wb").write(d)
print("patch_trace: patched rand() and the sound calls in", path)
