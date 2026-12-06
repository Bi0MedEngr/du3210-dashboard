#!/bin/sh
# Build a DU3210 firmware image that boots into the dashboard.
#
# Starts from the factory image and changes only:
#   - rootfs: adds /etc/tc_hook (S12app sources it instead of starting sdvcam)
#     and /etc/dash/{dash,run.sh,diag.sh,dash.conf,wpa.conf}; bumps the version
#     in /etc/img_config.cfg
#   - img_config.fex: same new version, so the updater accepts it
# Everything else (kernel, usr, the stock app, the updater) is byte-identical.
#
# Usage: build_image.sh FACTORY.img PARTS_DIR WIFI_SECRETS_H OUT_DIR [DASH_KEY_FILE]
#   PARTS_DIR is the factory image unpacked with awimage_unpack.py.
#   DASH_KEY_FILE (optional) holds the dashboard key; it is added to dash.conf as DASH_KEY.
#   Keep it out of the repo: the image is private, the repo is public.
# Needs: zig (via build.sh), squashfs-tools, python3, the rea-companion scripts.
set -e
FACT=$1 PARTS=$2 SECRETS=$3 OUT=$4 KEYFILE=$5
[ -n "$OUT" ] || { sed -n 2,18p "$0"; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
S=${REA_SCRIPTS:-$HOME/.claude/skills/rea-companion/scripts}  # awimage_*.py, sqfs_vendor_hdr.py
ROOTFS_MAX=$((5248 * 512))   # sys_partition.fex: rootfs size = 5248 sectors

mkdir -p "$OUT"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

"$HERE/build.sh" >/dev/null
V=$(python3 -c "import time;print(int(time.time()*1000))")
D=$(date +%Y%m%d-%H%M%S)
STAMP=$(date +%Y%m%d)

# --- rootfs
python3 -I $S/sqfs_vendor_hdr.py to-std "$PARTS"/30_*_rootfs.fex "$W/rootfs_std.sqfs" >/dev/null
unsquashfs -q -n -d "$W/root" "$W/rootfs_std.sqfs" 2>/dev/null || true  # /dev/console can't be created unprivileged
[ -f "$W/root/etc/init.d/S12app" ] || { echo "rootfs did not extract"; exit 1; }
grep -q 'source /etc/tc_hook' "$W/root/etc/init.d/S12app" || { echo "S12app has no tc_hook"; exit 1; }

mkdir -p "$W/root/etc/dash"
cp "$HERE/device/tc_hook" "$W/root/etc/tc_hook"
cp "$HERE/out/dash" "$HERE/device/run.sh" "$HERE/device/diag.sh" "$HERE/device/dash.conf" "$W/root/etc/dash/"
python3 -I "$HERE/make_wpa.py" "$SECRETS" "$W/root/etc/dash/wpa.conf"
if [ -n "$KEYFILE" ]; then
  K=$(tr -d ' \r\n' < "$KEYFILE")
  case "$K" in *[!A-Za-z0-9_-]*|"") echo "bad key file"; exit 1 ;; esac
  printf '\n# Dashboard key (from the build, not the repo)\nDASH_KEY=%s\n' "$K" >> "$W/root/etc/dash/dash.conf"
  echo "dash.conf: DASH_KEY added"
fi
chmod 755 "$W/root/etc/dash" "$W/root/etc/dash/dash" "$W/root/etc/dash/run.sh" "$W/root/etc/dash/diag.sh"
chmod 644 "$W/root/etc/tc_hook"
chmod 600 "$W/root/etc/dash/dash.conf"
chmod 600 "$W/root/etc/dash/wpa.conf"
sed -i '' -e "s/^version=.*/version=$V/" -e "s/^datetime=.*/datetime=$D/" "$W/root/etc/img_config.cfg"

mksquashfs "$W/root" "$W/rootfs_new_std.sqfs" -noappend -quiet -no-progress \
  -comp xz -b 262144 -all-root -no-xattrs -no-tailends \
  -p "/dev/console c 600 0 0 5 1" >/dev/null
python3 -I $S/sqfs_vendor_hdr.py to-vendor "$W/rootfs_new_std.sqfs" "$W/rootfs_vendor.sqfs" >/dev/null
python3 - "$W/rootfs_vendor.sqfs" "$ROOTFS_MAX" <<'EOF'
import sys
p, mx = sys.argv[1], int(sys.argv[2])
b = open(p, "rb").read()
b += b"\0" * ((-len(b)) % 65536)          # factory rootfs.fex is zero-padded to 64 KiB
assert len(b) <= mx, f"rootfs {len(b)} > partition {mx}"
open(p, "wb").write(b)
print(f"rootfs.fex {len(b)} bytes (partition {mx})")
EOF

# --- parts + image
mkdir -p "$W/parts"
cp "$PARTS"/*.fex "$W/parts/"
cp "$W/rootfs_vendor.sqfs" "$W/parts/"$(cd "$PARTS" && ls 30_*_rootfs.fex)
sed -i '' -e "s/^version=.*/version=$V/" -e "s/^datetime=.*/datetime=$D/" "$W/parts/"25_*_img_config.fex
IMG="$OUT/DU3210_firmware_$STAMP.img"
rm -f "$IMG"
python3 -I $S/awimage_pack.py "$FACT" "$W/parts" "$IMG"

# --- verify: re-unpack, only the expected entries differ, files present
python3 -I $S/awimage_unpack.py "$IMG" "$W/verify" >/dev/null
for f in "$PARTS"/*.fex; do
  b=$(basename "$f")
  cmp -s "$f" "$W/verify/$b" || echo "changed: $b"
done
python3 -I $S/sqfs_vendor_hdr.py to-std "$W/verify/"30_*_rootfs.fex "$W/v.sqfs" >/dev/null
unsquashfs -lln "$W/v.sqfs" | grep -E "etc/tc_hook|etc/dash/|dev/console"
unsquashfs -cat "$W/v.sqfs" etc/img_config.cfg | grep version
grep version "$W/verify/"25_*_img_config.fex
md5 -q "$IMG" > "$IMG.md5"
ls -l "$IMG"
