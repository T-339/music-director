#!/bin/sh
# build_card_system.sh: the Music Director system (Phase 5). Takes the OpenDingux system file (rootfs.squashfs) from
# a card, adds the Music Director so the handheld starts straight into it, and writes the result as the firmware's
# own update files. Nothing here is flashed: the handheld's start-up program (mininit) installs update_r.bin itself
# on the next start (it doesn't check update_r.bin.sha1; that is for checking the copy by hand), and keeps the old system as rootfs.squashfs.bak.
#
#   sh build_card_system.sh --rootfs path/to/rootfs.squashfs --app ../app/md-app --keyheld path/to/md-keyheld --out dir
#   (--gm path/to/md-gm.pack: the sampled instruments; ../build/md-gm.pack if not given, and left out if there's none)
#
# Needs: unsquashfs and mksquashfs 4.x with zstd, run as root (to keep the files' owners and the setuid bits), and
# Python 3 with Pillow for the start-up picture (optional). Use it only for a SPARE card: never the card with the
# firmware Terry uses every day. The firmware files are not in this repository (it's public): bring your own.
#
# What changes in the system:
#   /usr/share/music-director/  md-app, md-keyheld, md-start, md-stop, md-gm.pack, VERSION
#   /usr/sbin/frontend_start    runs md-start just before the usual menu (Select held at start: the menu only)
#   /etc/inittab                md-stop first at power-off, so the Music Director saves before anything unmounts
#   /etc/init.d                 Bluetooth and Avahi (network names) moved to /etc/init.d/off: a quicker start
#   /usr/share/opendingux/loading.png   the Music Director's start-up picture (the old one kept as loading-od.png)
set -e
ROOTFS= APP= KEYHELD= OUT= GM=
while [ $# -gt 0 ]; do
    case "$1" in
    --rootfs) ROOTFS=$2; shift 2 ;;
    --app) APP=$2; shift 2 ;;
    --keyheld) KEYHELD=$2; shift 2 ;;
    --out) OUT=$2; shift 2 ;;
    --gm) GM=$2; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done
[ -f "$ROOTFS" ] && [ -f "$APP" ] && [ -f "$KEYHELD" ] && [ -n "$OUT" ] || { sed -n '2,13p' "$0"; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
[ -n "$GM" ] || GM=$HERE/../build/md-gm.pack
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
VERSION="Music Director system $(date -u +%Y-%m-%d), app Build $(sed -n 's/^#define BUILD "\(.*\)"/\1/p' "$HERE/../app/main.c")"

echo "unpacking $ROOTFS"
unsquashfs -q -n -d "$WORK/root" "$ROOTFS" >/dev/null
R=$WORK/root
grep -q '^tty1::respawn:.*frontend_start' "$R/etc/inittab" || { echo "this isn't the OpenDingux system this was made for (no frontend_start in inittab)" >&2; exit 1; }
grep -q 'exec ~/.autostart' "$R/usr/sbin/frontend_start" || { echo "frontend_start isn't as expected" >&2; exit 1; }

echo "adding the Music Director"
install -d -m 755 "$R/usr/share/music-director"
install -m 755 "$APP" "$R/usr/share/music-director/md-app"
install -m 755 "$KEYHELD" "$R/usr/share/music-director/md-keyheld"
install -m 755 "$HERE/files/md-start" "$HERE/files/md-stop" "$R/usr/share/music-director/"
if [ -f "$GM" ]; then install -m 644 "$GM" "$R/usr/share/music-director/md-gm.pack"; echo "sampled instruments added"
else echo "no md-gm.pack: sampled sounds will play their synth stand-ins (make in handheld/ builds it)"; fi
echo "$VERSION" > "$R/usr/share/music-director/VERSION"

# frontend_start: the Music Director first, then the usual menu
awk '/^if \[ -x ~\/.autostart \]; then/ && !done {
        print "# The Music Director system (handheld/os in the Music Director repository): straight into the Music"
        print "# Director; Select held at start, or quitting it, gives the usual menu."
        print "if [ -x /usr/share/music-director/md-start ]; then"
        print "\t/usr/share/music-director/md-start"
        print "fi"
        print ""
        done = 1
     }
     { print }' "$R/usr/sbin/frontend_start" > "$WORK/fs" && cat "$WORK/fs" > "$R/usr/sbin/frontend_start"

# inittab: let the Music Director save before the other shutdown steps (which unmount everything)
awk '/^::shutdown:/ && !done { print "::shutdown:/usr/share/music-director/md-stop"; done = 1 } { print }' "$R/etc/inittab" > "$WORK/it" && cat "$WORK/it" > "$R/etc/inittab"

# a quicker start: no Bluetooth (the RG280V has none) and no network names
mkdir -p "$R/etc/init.d/off"
for s in S50bluetooth.sh S50avahi-daemon S05avahi-setup.sh; do
    [ -f "$R/etc/init.d/$s" ] && mv "$R/etc/init.d/$s" "$R/etc/init.d/off/"
done

# the start-up picture
if [ -f "$R/usr/share/opendingux/loading.png" ] && python3 -c 'import PIL' 2>/dev/null; then
    cp "$R/usr/share/opendingux/loading.png" "$R/usr/share/opendingux/loading-od.png"
    python3 "$HERE/make_splash.py" "$R/usr/share/opendingux/loading.png" && echo "start-up picture made"
fi

echo "packing"
mkdir -p "$OUT"
rm -f "$OUT/update_r.bin" "$OUT/update_r.bin.sha1"
mksquashfs "$R" "$OUT/update_r.bin" -comp zstd -b 131072 -noappend -quiet -no-progress >/dev/null
sha1sum "$OUT/update_r.bin" | cut -c1-40 > "$OUT/update_r.bin.sha1"
echo "$VERSION" > "$OUT/VERSION.txt"
echo "made $OUT/update_r.bin ($(du -k "$OUT/update_r.bin" | cut -f1) KB) and update_r.bin.sha1: $VERSION"
