# Question for the maintainers: is an incremental system-image update possible?

State right now: repository at `f863ea9`, built and on the phone. The new image (`LANGUAGES="en zh"`,
5.52 GB, includes the Chinese keyboard dictionaries and tokenizer) boots, and **Chinese input works**.
Loader is the upstream one (DSU extent fix included). DSU is 128 GB, `installed` + `disabled`.
`fb_hz=60` is in use (120 Hz still broken, separate issue).

## The question

Every system-image change now costs a `gsi_tool wipe` + a full 128 GB install (~10–15 min, iOS data
lost). Is there a supported way to replace `system_gsi` **in place**, keeping `/private/var`?

What we tried, and how it failed:

1. **Loader's `oem dsu patch OFFSET` + `fastboot stage`.** The loader only exposes fastboot while a
   kernel runs (product `xnuloader`), not in the menu state, and `fastboot flash`/writes are refused
   while a kernel runs (`a kernel is running (oem stop ends it)`), `oem stop` did not stop it. So this
   path was not reachable in the normal flow.
2. **Writing the pinned file from Android (root):** `dd` to `/data/gsi/dsu/system_gsi.img.0000`
   failed with a write error. Worse, `dd` (without `conv=notrunc`) truncated the file to 0 bytes on open
   before the write failed, which destroyed that DSU — we then did the wipe + reinstall. So the file
   looks read-only to us (fs-verity? pin semantics?), or requires something else.

Questions: is writing that file from Android supposed to work (and we did it wrong)? Is `oem dsu patch`
meant to be usable from the menu? Is there a `gsi_tool` / libfiemap way to replace the system image in
place? Or is wipe + `install-system.sh` the only intended route for now?

(Separately, `install-system.sh` has now been cut short **four times**: after `write system 100 %`,
`gsiservice` goes away and adb drops because gsid does its one-shot boot; the script's own
`gsi_tool disable` / `gsi_tool status` never run, so we always run `gsi_tool disable` by hand
afterwards. The DSU itself is fine each time.)
