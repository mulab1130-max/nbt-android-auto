"""Offline F11 ABI test. Run from the AA root with unicorn and pyelftools.
Uses the local image read-only. No QNX calls, network, or live HU access.
"""
import hashlib
import struct
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX as AX, UC_X86_REG_EDX as DX,
                               UC_X86_REG_EBX as BX, UC_X86_REG_EBP as BP,
                               UC_X86_REG_ESP as SP, UC_X86_REG_EIP as IP)

IMAGE = Path("local/HmiMain3D")
PLUGIN = Path(sys.argv[1] if len(sys.argv) > 1 else "build/cid-f11/libNbtAndroidAutoMain.so")
assert hashlib.sha256(IMAGE.read_bytes()).hexdigest() == "554b67d4d6317cfb1715d544874fae8ddd2c975be503c9e2514e2dc2f3a0d693"
cpu = Uc(UC_ARCH_X86, UC_MODE_32)
base = 0x20000000
heap = 0x30000000
stack = 0x31000000
stub = 0x32000000
for start, size in [(0x8048000, 0x1a00000), (base, 0x80000), (heap, 0x10000),
                    (stack, 0x10000), (stub, 0x10000)]:
    cpu.mem_map(start, size)
read, write = cpu.mem_read, cpu.mem_write
reg, setreg = cpu.reg_read, cpu.reg_write


def get(addr):
    return struct.unpack("<I", read(addr, 4))[0]


def put(addr, val):
    write(addr, struct.pack("<I", val & 0xffffffff))


def load(path, bias):
    with path.open("rb") as f:
        elf = ELFFile(f)
        for seg in elf.iter_segments():
            if seg["p_type"] == "PT_LOAD":
                write(bias + seg["p_vaddr"], seg.data())
        if not bias:
            return
        for rel in elf.get_section_by_name(".rel.dyn").iter_relocations():
            if rel["r_info_type"] == 8:
                addr = bias + rel["r_offset"]
                put(addr, get(addr) + bias)
        for i, rel in enumerate(elf.get_section_by_name(".rel.plt").iter_relocations()):
            name = elf.get_section_by_name(".dynsym").get_symbol(rel["r_info_sym"]).name
            addr = stub + 16 * i
            put(bias + rel["r_offset"], addr)
            imports[addr] = name
        return {s.name: bias + s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}


def sym(part):
    result, = [addr for name, addr in symbols.items() if part in name and not name.startswith("_ZZ")]
    return result


imports = {}
load(IMAGE, 0)
symbols = load(PLUGIN, base)
pcc, calls, popup, legacy, node, ctx, service, errno, record = [heap + 0x1000 * i for i in range(1, 10)]
vtable = 0x0961a660
ctx_table = stub + 0x2000
lookup = stub + 0x4000
end = stub + 0xf000
frame = stack + 0xc000
maps = [(0x8048000, 0x9855000, 1, 0), (heap, heap + 0x10000, 0, 1),
        (stub, stub + 0x10000, 1, 0)]
write(heap, b"".join(struct.pack("<QQii", *m) for m in maps))
for addr, val in [(ctx, ctx_table), (ctx_table + 16, lookup), (service, vtable),
                  (pcc, 0x0957c688), (pcc + 0x38, calls), (calls + 0x34, 1),
                  (pcc + 0x54, popup), (pcc + 0x64, popup), (popup + 4, 42),
                  (legacy + 0xc4, ctx), (legacy + 0x2c4, node), (node + 12, 42),
                  (node + 16, 77), (frame + 8, pcc), (frame - 0x1c, 8)]:
    put(addr, val)
files = set()
delegated = []
busy = False
invalidate = False
now = 3000
session = sym("cidL7sessionE")


def callback(uc, address, size, user):
    sp = reg(SP)
    def arg(n):
        return get(sp + 4 * n)
    result = 0
    if address in imports:
        name = imports[address]
        if name == "__get_errno_ptr":
            result = errno
        elif name == "memcpy":
            write(arg(1), bytes(read(arg(2), arg(3))))
            result = arg(1)
        elif name == "access":
            name = bytes(read(arg(1), 128)).split(b"\0")[0].split(b"/")[-1]
            if name not in files:
                put(errno, 2)
                result = 0xffffffff
            # The focus was lost and regained while the callback was
            # checking the call file. The old generation cannot suppress.
            if invalidate and name == b"nbt-aa-call":
                put(session + 40, get(session + 40) + 1)
        elif name == "pthread_mutex_trylock":
            result = int(busy)
        elif name not in ("pthread_mutex_lock", "pthread_mutex_unlock"):
            raise AssertionError(name)
    elif address == lookup:
        assert arg(1) == ctx and arg(2) == 23
        result = service
    elif address == 0x080b45d8:
        result = legacy
    elif address == 0x080bfd00:
        result = heap + 0xa000
    elif address == 0x09047d38:
        result = record
    elif address == 0x08992394:
        delegated.append(tuple(arg(i) for i in range(1, 10)))
        result = 0x55
    elif address == clock:
        result = now
        setreg(DX, 0)
    else:
        assert address == log
    setreg(AX, result)
    setreg(SP, sp + 4)
    setreg(IP, arg(0))


clock, log = sym("6now_msEv"), sym("4plogEPKci")
for addr in [*imports, lookup, 0x080b45d8, 0x080bfd00, 0x09047d38, 0x08992394, clock, log]:
    cpu.hook_add(UC_HOOK_CODE, callback, begin=addr, end=addr)


def run(start, stop=end):
    cpu.emu_start(start, stop, count=4000000)
    assert reg(IP) == stop, hex(reg(IP))


def bind():
    # GCC 4.4.2 uses internal regparm for the local bind helper.
    setreg(AX, heap)
    setreg(DX, len(maps))
    setreg(SP, frame - 0x100)
    put(reg(SP), end)
    put(reg(SP) + 4, ctx)
    run(sym("cidL4bindE"))
    return reg(AX) & 255


def ring(active=False):
    delegated.clear()
    setreg(BP, frame)
    setreg(SP, frame - 0x80)
    setreg(BX, pcc)
    setreg(DX, 1)
    run(0x086728d9 if active else 0x08672810, 0x0867294d if active else 0x0867297a)
    assert reg(SP) == frame - 0x80 and reg(BP) == frame
    return delegated.copy()


def front():
    write(session, struct.pack("<Iq?3x??2xiqq", 0, 0, False, True, False, 3, now, 0))


normal, answer = ring(), ring(True)
assert len(normal) == len(answer) == 1
assert normal[0][:6] == (service, 77, 3, 42, 4, 0)
assert answer[0][:6] == (service, 77, 3, 42, 1, 0)
old = bytes(read(0x08672000, 1))
write(0x08672000, bytes([old[0] ^ 1]))
assert not bind() and get(service) == vtable
write(0x08672000, old)
put(service, vtable + 4)
assert not bind() and get(service) == vtable + 4
put(service, vtable)
assert bind()
shadow = get(service)
assert shadow == sym("cidL5tableE") + 8
assert all(get(shadow + i*4) == get(vtable + i*4) for i in range(-2, 11) if i != 2)
def manual(selected):
    delegated.clear()
    setreg(SP, frame - 0x200)
    put(reg(SP), end)
    for i, value in enumerate(normal[0], 1):
        put(reg(SP) + 4*i, value)
    run(get(selected + 8))
    assert delegated == normal and reg(AX) == 0x55


assert ring() == normal
front()
manual(shadow)
assert ring(True) == answer
assert not ring()
files.add(b"nbt-aa-call")
assert not ring(True)
put(frame - 0x1c, 9)
assert ring(True) == answer
for name in [b"nbt-aa-hidden", b"nbt-aa-leave", b"nbt-aa-phone-back", b"cid-popup.off"]:
    front()
    files.add(name)
    assert ring() == normal
    files.remove(name)
front()
busy = True
assert ring() == normal
busy = False
invalidate = True
assert ring() == normal
invalidate = False
write(record+1, b"\x01")
assert ring() == normal
write(record+1, b"\x00")
put(calls+0x34, 2)
assert ring() == normal
put(calls+0x34, 1)
front()
now += 601
assert ring() == normal
front()
assert not ring()
setreg(SP, frame - 0x100)
put(reg(SP), end)
run(sym("7cidStopEv"))
assert get(service) == vtable and ring() == normal
manual(shadow)  # A reader can retain the old service table across teardown.
print("PASS: QNX x86 binding, both PCC paths, OEM delegation, contention, leave, NAD, stale, teardown")
