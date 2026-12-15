# Question for the maintainers: how do we get logs out of a running iOS?

Repo `f863ea9`, iOS 27 boots, Chinese UI + keyboard work, DSU 128 GB, `fb_hz=60`. The phone is **hot at
idle**, doing nothing (you suspected a background process crashing in a loop — we have no evidence either way).

What we tried to get evidence:

1. **`cpuload=2000` + `loader_return_after=N` (N = 3, 20, 90 s)** with the full iOS running: the kernel
   **never returns to the loader**. The 93 MiB region in slot b only ever holds the jump-time snapshot
   (63 lines: loader log up to "jumping to ..."), no kernel log and no `cpuload` lines. The kernel only
   came back by itself when it halted on its own (e.g. when `launchd` was missing, before the DSU fix).
2. **Settings → Privacy & Security → Analytics & Improvements → Analytics Data** is empty / does not load
   (so either `ReportCrash` is not wired up, or there are no reports yet — we cannot tell which).

So we have no userspace logs and no way to see which process (if any) is spinning.

Question: **what is the supported way to get logs from a running iOS (or from a boot that never ends)?**

- Is there a way to make the kernel return to the loader **on demand** with the GUI up — a USB command,
  a key combination, an `oem` command — or does `loader_return_after` only work for test runs?
- If not: can the kernel log / syslog be written somewhere we can read after the fact from HyperOS
  (another region of slot b, a file in the DSU), or over USB while it runs?
- Where would crash reports be kept if `ReportCrash` works, and is it safe to read them out of the DSU
  raw from Android root (we can `dd` `/data/gsi/dsu/system_gsi.img.0000` from HyperOS)?
- Any hint where the idle heat comes from (a known spinning daemon on first boot, backboardd, Metal,
  thermal)? `thermal` is at its default (log-only); `fb_threads=8` did not help and made it hotter.

We're doing a raw read of the DSU data area from Android in the meantime, looking for `.ips` crash
reports, but if there is a proper way to get logs it would be much better.

Thanks!
