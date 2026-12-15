# ramfs `corrupt list around element` panic — fixed by 824fac3

Seen several times on this phone (boot to lock screen or a few minutes into a run, mostly with a SIM registered):

```
== PANIC: panic: corrupt list around element 0xfffffff446075e40 at pc 0xfffffff00779db10, lr 0xfffffff00779d964
```

Symbolication of the addresses (kernel built from main f52995f): both in `_ramfs_node_free`
(`pc` +0x304, `lr` +0x158). The hard-trap message comes from XNU's safe unlink check in `sleh.c`
(`XNU_HARD_TRAP_SAFE_UNLINK`) when removing a node from the ramfs changed list (`rm_changed`).

It was introduced by the `/private/var` delta commit `ddaf283` (ramfs flash: commit only what changed).
Root cause confirmed by upstream `824fac3` (*ramfs: mark a new node under the mount lock*): `ramfs_node_alloc`
called `ramfs_mark()` before `ramfs_make` took the mount lock, so two concurrent creations (or one during a
commit) corrupted the changed list; the node is now marked where it is named, under the lock.

Verified: after pulling 824fac3 (kernel rebuilt) the panic no longer appears; the logs show
`ramfs-flash: commit ... (timer, delta)` running without a panic.

Before 824fac3 we had worked around it locally by forcing full commits (`rf_full_wanted` → always true); no longer
needed.
