#!/usr/bin/env python3
"""Fix libogc2's _CPU_ISR_Disable in the linked program (before elf2dol).

The macro (ogc/machine/processor.h) is: mfmsr rX; rlwinm rY,rX,0,17,15;
mtmsr rY. Between mfmsr and mtmsr interrupts are still on: if one comes
there and switches thread, libogc2 may hand the floating point registers to
another thread and give ours back with MSR[FP] off, so its next float traps
and reloads them. mtmsr then writes the OLD MSR, FP still on: the thread goes
on with another thread's float registers and nobody notices. On the Wii:
one frame of an element with a scale or place that makes no sense (log
"img panel cover ... scale 0,1000%", 21/11), elements not drawn for a frame,
lines and triangles.

Fix: the mask also clears FP (and PR, always 0 here): rlwinm rY,rX,0,19,15.
The next float traps, and libogc2's fpu_exceptionhandler gives the thread
its own registers (when it already owns them it just turns FP back on).
Each "disable" is patched where it is, in libogc2 and in our code alike;
the FP handler and the context switch itself are left as they are: they
use the float registers with interrupts off on purpose.

Usage: msr_fp_fix.py program.elf   (changes it in place; a second run finds
nothing more to do)
"""
import struct, sys

SKIP = ('__thread_dispatch_fp', 'fpu_exceptionhandler', '_cpu_context')

def main(path):
    data = bytearray(open(path, 'rb').read())
    shoff, = struct.unpack_from('>I', data, 0x20)
    shentsize, shnum = struct.unpack_from('>HH', data, 0x2E)
    secs = [struct.unpack_from('>IIIIIIIIII', data, shoff + i * shentsize) for i in range(shnum)]
    # function ranges to leave alone
    skip = []
    for s in secs:
        if s[1] != 2:  # SHT_SYMTAB
            continue
        strtab = secs[s[6]]
        for off in range(s[4], s[4] + s[5], 16):
            name_off, value, size, info, _, _ = struct.unpack_from('>IIIBBH', data, off)
            n = data[strtab[4] + name_off:data.index(b'\0', strtab[4] + name_off)].decode()
            if (info & 0xF) == 2 and n.startswith(SKIP):
                skip.append((value, value + max(size, 4), n))
    patched = left = 0
    for s in secs:
        if s[1] != 1 or not (s[2] & 4):  # PROGBITS, executable
            continue
        addr, off, size = s[3], s[4], s[5]
        for i in range(0, size - 4, 4):
            w, = struct.unpack_from('>I', data, off + i)
            # rlwinm rY,rX,0,17,15 (Rc 0)
            if (w >> 26) != 21 or (w >> 11) & 31 or (w >> 6) & 31 != 17 or (w >> 1) & 31 != 15 or w & 1:
                continue
            ra = (w >> 16) & 31
            nxt, = struct.unpack_from('>I', data, off + i + 4)
            if nxt != (0x7C000124 | (ra << 21)):  # mtmsr rY
                continue
            pc = addr + i
            if any(a <= pc < b for a, b, _ in skip):
                left += 1
                continue
            struct.pack_into('>I', data, off + i, (w & ~(31 << 6)) | (19 << 6))
            patched += 1
    if patched == 0:
        # a new libogc2 with another "interrupts off": the program would go
        # out without the fix, silently (24/11: libogc2 keeps the race)
        sys.exit('msr_fp_fix: no interrupt disable found to fix: check libogc2 (processor.h, _CPU_ISR_Disable)')
    open(path, 'wb').write(data)
    print('msr_fp_fix: %d interrupt disables also turn FP off (%d left: FP handler, context switch)' % (patched, left))

if __name__ == '__main__':
    main(sys.argv[1])
