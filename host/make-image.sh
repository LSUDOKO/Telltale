#!/bin/sh
# Build a QNX 8.0 QEMU image that boots straight into the Telltale cockpit:
# Screen on its virtual display, QNX's VNC server, then supervisor starting
# signald, telltaled, clusterd, ivi and replay from /system/telltale.
#
#   source <sdp>/qnxsdp-env.sh
#   make qnx                          # build the QNX binaries first
#   host/make-image.sh [image-dir]    # default: ~/qnx-image-telltale
#   host/run-qemu.sh <image-dir>/output
#
# Why a virtual display: QNX SDP 8.0 has no VirtIO display driver in the free
# licence's package list, so mkqnximage --graphics=yes cannot be used on QEMU.
# Screen's software renderer needs no display hardware.
set -eu
repo=$(cd "$(dirname "$0")/.." && pwd)
dir=${1:-$HOME/qnx-image-telltale}
arch=x86_64

[ -n "${QNX_TARGET:-}" ] || { echo "make-image.sh: source qnxsdp-env.sh first" >&2; exit 1; }
t=$QNX_TARGET/$arch
need() { [ -e "$t/$1" ] || { echo "make-image.sh: $1 not in the SDP; install \"$2\" with the Software Center" >&2; exit 1; }; }
need sbin/screen            "QNX SDP 8.0 Screen Base Graphics"
need lib/dll/screen-sw.so   "QNX SDP 8.0 Screen Base Graphics"
need bin/vncserv            "QNX SDP 8.0 VNC server for QNX Screen"
b=$repo/build/$arch
bins="signald telltaled clusterd ivi replay supervisor faultctl ttgrab"
for f in $bins; do
    [ -f "$b/$f" ] || { echo "make-image.sh: build/$arch/$f missing; run make qnx first" >&2; exit 1; }
done

key=
for k in "$HOME/.ssh/id_ed25519.pub" "$HOME/.ssh/id_rsa.pub"; do
    [ -f "$k" ] && { key=$k; break; }
done
[ -n "$key" ] || { echo "make-image.sh: no ssh public key in ~/.ssh (make one with ssh-keygen)" >&2; exit 1; }

mkdir -p "$dir/local/snippets" "$dir/local/telltale"
# installed under /system/telltale instead of /data/tt
sed 's|/data/tt|/system/telltale|g' "$repo/target/etc/programs.conf" > "$dir/local/telltale/programs.conf"

files=$dir/local/snippets/system_files.custom
cat > "$files" <<EOF
# Written by Telltale host/make-image.sh. Paths on the left are inside the
# system partition (mounted at /system); on the right, files from the SDP or
# from the Telltale build.

# Screen with its software renderer, and the VNC server
/bin/screen=sbin/screen
/bin/vncserv=bin/vncserv
/lib/libscreen.so.1=usr/lib/libscreen.so.1
/lib/libWFD.so.1=usr/lib/libWFD.so.1
/lib/libscrmem.so.1=lib/libscrmem.so.1
/lib/libmemobj.so.1=lib/libmemobj.so.1
/lib/libswblit.so=usr/lib/libswblit.so.1
/lib/libyuv.so=usr/lib/libyuv.so
/lib/libpng16.so.16=usr/lib/libpng16.so.16
/lib/dll/screen-sw.so=lib/dll/screen-sw.so
/lib/dll/screen-stdbuf.so=lib/dll/screen-stdbuf.so
/telltale/etc/graphics.conf=$QNX_TARGET/usr/share/screen/graphics-virtual-display.conf

# Telltale
/telltale/etc/programs.conf=$dir/local/telltale/programs.conf
/telltale/etc/drive.txt=$repo/target/etc/drive.txt
[perms=0755] /telltale/etc/start.sh=$repo/target/etc/start.sh
[perms=0755] /telltale/etc/faultmatrix.sh=$repo/target/etc/faultmatrix.sh
EOF
for f in $bins; do echo "[perms=0755] /telltale/bin/$f=$b/$f" >> "$files"; done

cat > "$dir/local/snippets/post_start.custom" <<'EOF'
# Written by Telltale host/make-image.sh: Screen on the virtual display, the
# VNC server on port 5900, then the cockpit under supervisor.
screen -c /system/telltale/etc/graphics.conf
vncserv
PREFIX=/system/telltale sh /system/telltale/etc/start.sh > /dev/null 2>&1
EOF

cat > "$dir/local/snippets/profile.custom" <<'EOF'
# Written by Telltale host/make-image.sh
export PATH=$PATH:/system/telltale/bin
EOF

cd "$dir"
mkqnximage --noprompt --type=qemu --arch=$arch --graphics=no --ssh-ident="$key" --build
echo "make-image.sh: image in $dir/output; boot it with host/run-qemu.sh $dir/output"
