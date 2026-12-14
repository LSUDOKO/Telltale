#!/bin/sh
# Boot a QNX 8.0 x86_64 QEMU image built by host/make-image.sh.
#
#   host/run-qemu.sh <image-dir>/output
#   host/run-qemu.sh --dry-run <dir>     print the QEMU command only
#
# Then:  ssh -p 2222 root@localhost          shell on the guest
#        host/vncshot.py localhost:5900 a.png  picture of the QNX display
#
# QNX SDP 8.0 (free licence) has no VirtIO display driver, so Screen runs on
# its virtual display inside the guest and QNX's VNC server shows it.
#
# Environment: TELLTALE_SSH_PORT (2222), TELLTALE_VNC_PORT (5900),
#              TELLTALE_QMP (/tmp/telltale-qmp.sock), TELLTALE_SMP (2)
set -eu
dry=0
if [ "${1:-}" = "--dry-run" ]; then dry=1; shift; fi
dir=${1:?usage: run-qemu.sh [--dry-run] <image-dir>}
first() { for f in "$@"; do [ -f "$f" ] && { echo "$f"; return; }; done; echo "$1"; }
ifs=$(first "$dir/ifs.bin" "$dir"/*.ifs)
disk=$(first "$dir/disk-qemu" "$dir"/disk-qemu*)
port=${TELLTALE_SSH_PORT:-2222}
vnc=${TELLTALE_VNC_PORT:-5900}
qmp=${TELLTALE_QMP:-/tmp/telltale-qmp.sock}
accel=tcg
[ -w /dev/kvm ] && accel=kvm
set -- qemu-system-x86_64 \
    -accel "$accel" -cpu max -smp "${TELLTALE_SMP:-2}" -m 2G \
    -kernel "$ifs" \
    -drive "file=$disk,format=raw,if=ide" \
    -netdev "user,id=net0,hostfwd=tcp::$port-:22,hostfwd=tcp::$vnc-:5900" -device virtio-net-pci,netdev=net0 \
    -device virtio-rng-pci \
    -qmp "unix:$qmp,server=on,wait=off" \
    -display none -serial mon:stdio
if [ $dry -eq 1 ]; then echo "$@"; exit 0; fi
for f in "$ifs" "$disk"; do [ -f "$f" ] || { echo "run-qemu.sh: $f not found" >&2; exit 1; }; done
rm -f "$qmp"
echo "telltale: guest ssh at localhost:$port, QNX display (VNC) at localhost:$vnc"
exec "$@"
