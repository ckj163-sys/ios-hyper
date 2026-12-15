# Status-bar carrier name garbled — fixed locally (2026-12-14 20:30 CST)

## Symptom

Status bar next to the SIM shows `-N?V?y?R LTE` instead of `中国移动 LTE`. Settings → General → About
shows the carrier correctly (它走 cellular.m 的 carrier bundle 路径), so only the status-bar path was wrong.

## Cause

The status bar's carrier name is `kern.hakios.cellular_operator` (SpringBoard's `libhakios-sb.dylib` reads
the sysctl and makes a UTF-8 CFString). The kernel fills it from the modem's **QMI NAS "Current PLMN"**
(TLV 0x12), whose description is **UTF-16LE** on this modem: 中国移动 = `2D 4E FD 56 FB 79 BB 52`.
`drivers/board/nas.c` copied those bytes as ASCII and turned every non-printable byte into `?`:

```
next.operator_name[i] = value[5+i] >= 0x20 && value[5+i] <= 0x7e ? value[5+i] : '?';
```

→ `-N?V?y?R` (2D='-', 4E='N', FD='?', 56='V', FB='?', 79='y', BB='?', 52='R'). Exactly what was on screen.

## Local fix

`drivers/board/nas.c`: a `plmn_utf16()` helper (UTF-16LE → UTF-8, surrogate pairs handled); all-printable
ASCII is still taken as-is (older modems), anything else is decoded as UTF-16LE. The TLV 0x12 branch now
calls it instead of the ASCII filter. Kernel rebuilt (`ONLY=kernel`), boot image rebuilt (`ONLY=boot`),
written to slot b; status bar now shows **中国移动 LTE**.

Note: the SIM/network name from `Get PLMN Name` (TLV 0x44, `plmn_text()` with encoding 1 = UCS-2) still
turns non-ASCII into `?`; the operator name path above is the one the status bar uses today.

## Related: frame-copy threads

Developer says only **7 of the 8 cores** can be brought up by the system. `BOOT_ARGS_EXTRA=fb_hz=60
fb_threads=7` (was `4`, the default) makes the UI noticeably smoother to the tester (subjective). Still
60 Hz; the panel 120 Hz switch is a separate, unfixed bug (findings-6).

Running image: `boot_b` sha256 `fd999e61cff255602a76c37ba25e1d8e50c46781de32d7e7af62538e9f739b27`,
`BOOT_ARGS_EXTRA=fb_hz=60 fb_threads=7`, system `system27.apfs` sha256 `5b06dd25…` (en+zh, Chinese
keyboard OK), DSU 128 GB installed + disabled.
