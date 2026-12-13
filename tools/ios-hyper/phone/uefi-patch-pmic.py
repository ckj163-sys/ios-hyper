#!/usr/bin/env python3
"""Write PmicDxeLa.patched.efi for popsicle from the phone's stock PmicDxeLa.efi.

1. 0x4208: nop the three calls OnePlus nops at their 0x41c4 (located by masked instruction match).
2. 0x1f834: return EFI_SUCCESS from the SDAM "BOOT Error Code" routine (OnePlus stubs it at 0x2768c);
   on this phone it writes PMIC 0 register 0x9b88 through SPMI, which the boot loader has locked (crash at
   SPMI+0x5a48, FAR 0x0c900808).
3. 0x43a0: return success from the ADC bring-up pm_pmicdxe_init calls (AdcDeviceInit.c); its SPMI channel
   0x102 is locked too (test 4: FAR 0x0ca02008 via 0x43b4 -> 0x21140 -> 0x2127c -> 0x213fc -> 0xaa64).
   The ADC only feeds battery/temperature readings to the charger; this UEFI does not need it.
Every site's original bytes are checked before anything is written ("prologue": must start a function).
"""
import sys
from pathlib import Path

import os
D = Path(os.environ["DEVICE"]) / "QcomPkg/Drivers/PmicDxe"
STOCK, OUT, INF = D / "PmicDxeLa.efi", D / "PmicDxeLa.patched.efi", D / "PmicDxeLa.inf"

NOP, MOV_W0_WZR, RET = "1f2003d5", "e0031f2a", "c0035fd6"
PATCHES = [
    # (offset, expected original words with their bl immediates as found in this binary, replacement)
    (0x4208, None, NOP + "f303002a" + NOP + "1400132a" + NOP),
    (0x1F834, "fd7bbea9" + "f30b00f9", MOV_W0_WZR + RET),
    (0x43A0, "prologue", MOV_W0_WZR + RET),
]


def is_prologue(data, off):
    """off begins a function: the previous instruction is ret/b, this one is 'stp x29, x30, [sp, #-N]!' or 'sub sp, sp, #N'."""
    w = int.from_bytes(data[off:off + 4], "little")
    prev = int.from_bytes(data[off - 4:off], "little")
    stp_fp_lr_pre = (w & 0xFFC07FFF) == 0xA9807BFD
    sub_sp = (w & 0xFF8003FF) == 0xD10003FF
    prev_ret_or_b = prev == 0xD65F03C0 or (prev & 0xFC000000) == 0x14000000
    return (stp_fp_lr_pre or sub_sp) and prev_ret_or_b


def main():
    data = bytearray(STOCK.read_bytes())
    for off, expect, new in PATCHES:
        new_b = bytes.fromhex(new)
        cur = bytes(data[off:off + len(new_b)])
        if expect == "prologue":
            if not is_prologue(data, off):
                sys.exit(f"0x{off:x}: not a function start ({cur.hex()}); nothing written")
        elif expect is not None and cur != bytes.fromhex(expect):
            sys.exit(f"0x{off:x}: unexpected original bytes {cur.hex()} (want {expect}); nothing written")
        if expect is None:
            # The call site: words 0, 2 and 4 must be bl, words 1 and 3 the movs/orrs kept as-is.
            w = [int.from_bytes(cur[i:i + 4], "little") for i in range(0, len(cur), 4)]
            if not all((w[i] & 0xFC000000) == 0x94000000 for i in (0, 2, 4)) or cur[4:8] != new_b[4:8] or cur[12:16] != new_b[12:16]:
                sys.exit(f"0x{off:x}: not the expected bl/mov/bl/orr/bl sequence ({cur.hex()}); nothing written")
        data[off:off + len(new_b)] = new_b
        print(f"0x{off:x}: {cur.hex()} -> {new_b.hex()}")
    OUT.write_bytes(data)
    INF.write_text(INF.read_text().replace("PE32|PmicDxeLa.efi|", "PE32|PmicDxeLa.patched.efi|"))
    print(f"wrote {OUT.name}; {INF.name} -> {OUT.name}")


if __name__ == "__main__":
    main()
