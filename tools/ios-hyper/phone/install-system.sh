#!/bin/bash
# tools/ios-hyper/phone/install-system.sh SYSTEM.apfs [64|128|256]: the FIRST install of the iOS system image on YOUR phone
# (in HyperOS, USB debugging, root for the shell): Android's own Dynamic System Update makes a reserved file in /data (a
# "DSU" of 64, 128 or 256 GB: iOS's storage, what Settings shows as its capacity -- asked when not given) with the system
# image at its start and zeros after; then it is DISABLED, so HyperOS keeps starting as before. The boot loader finds that
# file on the storage and iOS runs from it: the system image (read only, ~5 GB) at its start, iOS's own data (apps,
# photos, settings: /private/var) in the rest. That space is taken from HyperOS' free space and is gone from HyperOS.
#
# WRITES TO THE PHONE: /data (free space is checked first: SIZE + 16 GB). Undo, from HyperOS: adb shell su -c 'gsi_tool wipe'
# (that deletes iOS's data too). Later system images go through the loader (dsu-update), not through here.
# A phone that already has a DSU is refused: wipe it first if that is what you want.
set -euo pipefail
IMG=${1:?usage: install-system.sh SYSTEM.apfs [64|128|256]   (the storage for iOS in GB; asked when not given)}
GB=${2:-}
die() { echo "install-system.sh: $*" >&2; exit 1; }
if [ -z "$GB" ]; then
	[ -t 0 ] || die "give iOS's storage size: 64, 128 or 256 (GB)"
	echo "How much of the phone's storage should iOS get? It is taken from HyperOS' free space."
	echo "  64  GB   (about 55 GB for your apps and files in iOS)"
	echo "  128 GB   (about 119 GB)"
	echo "  256 GB   (about 247 GB)"
	read -r -p "64, 128 or 256 [256]: " GB
	GB=${GB:-256}
fi
case $GB in
	64|128|256) ;;
	*) die "iOS's storage size must be 64, 128 or 256 (GB), not '$GB'";;
esac
SIZE=$((GB * 1000000000))         # (decimal GB, as phones count them: Settings shows exactly 64/128/256 GB)
STORE=$((2042368 * 4096))         # where iOS's data begins (bsd/dev/board/ufs.c UFS_WRITE_FIRST): the image must end before
TMP=/data/local/tmp/ios-hyper-system.img
[ -s "$IMG" ] || die "no $IMG"
isz=$(stat -c %s "$IMG")
[ $((isz % 4096)) = 0 ] || die "$IMG is not whole 4 KB blocks"
[ "$isz" -lt "$STORE" ] || die "$IMG ($isz bytes) reaches iOS's data area at $STORE"
# (tr -d '\r': Windows' adb.exe, used from WSL, ends its lines with CR LF)
ad() { adb "$@" | tr -d '\r'; }
su_() { adb exec-out su -c "$1" | tr -d '\r'; }
[ "$(adb get-state 2>/dev/null | tr -d '\r')" = device ] || die "no phone in HyperOS on adb"
[ "$(ad shell getprop ro.product.device)" = popsicle ] || die "this is not a Xiaomi 17 Pro Max (popsicle)"
[ "$(su_ 'id -u')" = 0 ] || die "no root for the shell (grant \"Shell\" in KernelSU/Magisk)"
status=$(su_ 'gsi_tool status' | head -1)
[ "$status" != installed ] || die "this phone already has a DSU (gsi_tool status: installed). To replace it (iOS's data goes with it): adb shell su -c 'gsi_tool wipe', then run this again"
free=$(su_ 'df /data | tail -1' | awk '{print $4 * 1024}')   # (toybox df: 1K blocks; -B1 is not supported)
need=$((SIZE + isz))
free_gb=$((free / 1000000000)); need_gb=$((need / 1000000000))
[ "$free" -gt $((need + 16 * 1024 * 1024 * 1024)) ] ||
	die "HyperOS has $free_gb GB free; $GB GB for iOS needs $need_gb GB + 16 GB to spare: choose a smaller size, or free some space"
echo "install-system.sh: copying the system image to the phone ($((isz / 1000000)) MB)"
adb push "$IMG" "$TMP" > /dev/null
want=$(sha256sum < "$IMG" | cut -c1-64)
[ "$(su_ "sha256sum $TMP" | cut -c1-64)" = "$want" ] || { su_ "rm -f $TMP"; die "the copy on the phone is not the image: nothing installed"; }
echo "install-system.sh: making the $((SIZE / 1000000000)) GB DSU (image + zeros: this takes a while)"
su_ "{ cat $TMP; head -c $((SIZE - isz)) /dev/zero; } | gsi_tool install --gsi-size $SIZE --userdata-size 1073741824" ||
	{ su_ "rm -f $TMP"; die "gsi_tool install failed (adb shell su -c 'gsi_tool wipe' cleans up a half install)"; }
su_ "rm -f $TMP"
for try in 1 2 3 4 5; do        # (gsid may still be busy right after the install: exit 70)
	if su_ 'gsi_tool disable'; then break; fi
	[ $try = 5 ] && die "the DSU is installed but NOT disabled: run adb shell su -c 'gsi_tool disable' before restarting"
	sleep 5
done
su_ 'gsi_tool status'
echo "install-system.sh: done. The DSU is installed and disabled: HyperOS starts as before, the boot menu starts iOS from it."
