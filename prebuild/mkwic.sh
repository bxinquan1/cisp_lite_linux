#!/usr/bin/env bash
# mkwic - Build a KV260-style SD WIC image (FAT32 boot + ext4 rootfs)
# Usage: mkwic --out xxx.wic --boot ./boot --rootfs ./rootfs
set -euo pipefail

OUT=""
BOOT_DIR=""
ROOTFS_DIR=""
BOOT_SIZE_MB=512
IMAGE_SIZE_MB=0          # 0 = auto
EXTRA_MB=256             # free space after rootfs when auto-sizing
FS_LABEL_BOOT="boot"
FS_LABEL_ROOT="root"

die()  { echo "error: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null 2>&1 || die "missing command: $1"; }

usage() {
  cat <<EOF
Usage: $(basename "$0") --out FILE.wic --boot BOOT_DIR --rootfs ROOTFS_DIR [options]

Required:
  --out PATH          Output .wic / .img path
  --boot DIR          Directory with boot.bin, Image, system.dtb, ...
  --rootfs DIR        Expanded root filesystem directory

Options:
  --boot-size MB      FAT32 boot partition size (default: ${BOOT_SIZE_MB})
  --image-size MB     Total image size; 0 = auto from rootfs (default: 0)
  --extra-mb MB       Extra free space when auto-sizing (default: ${EXTRA_MB})
  --boot-label NAME   FAT label (default: ${FS_LABEL_BOOT})
  --root-label NAME   ext4 label (default: ${FS_LABEL_ROOT})
  -h, --help          Show help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --out)        OUT="${2:-}"; shift 2 ;;
    --boot)       BOOT_DIR="${2:-}"; shift 2 ;;
    --rootfs)     ROOTFS_DIR="${2:-}"; shift 2 ;;
    --boot-size)  BOOT_SIZE_MB="${2:-}"; shift 2 ;;
    --image-size) IMAGE_SIZE_MB="${2:-}"; shift 2 ;;
    --extra-mb)   EXTRA_MB="${2:-}"; shift 2 ;;
    --boot-label) FS_LABEL_BOOT="${2:-}"; shift 2 ;;
    --root-label) FS_LABEL_ROOT="${2:-}"; shift 2 ;;
    -h|--help)    usage; exit 0 ;;
    *)            die "unknown argument: $1 (try --help)" ;;
  esac
done

[[ -n "$OUT" ]]        || die "--out is required"
[[ -n "$BOOT_DIR" ]]   || die "--boot is required"
[[ -n "$ROOTFS_DIR" ]] || die "--rootfs is required"
[[ -d "$BOOT_DIR" ]]   || die "boot dir not found: $BOOT_DIR"
[[ -d "$ROOTFS_DIR" ]] || die "rootfs dir not found: $ROOTFS_DIR"

need dd; need parted; need losetup; need mkfs.vfat; need mkfs.ext4
need mount; need umount; need rsync; need du; need awk

# Warn if common KV260 boot files are missing
for f in boot.bin Image system.dtb; do
  if [[ ! -e "$BOOT_DIR/$f" ]]; then
    echo "warning: $BOOT_DIR/$f not found" >&2
  fi
done

# Auto image size: boot + rootfs used + overhead + extra
if [[ "$IMAGE_SIZE_MB" -eq 0 ]]; then
  ROOTFS_MB=$(du -sm "$ROOTFS_DIR" | awk '{print $1}')
  # ext4 overhead ~10% + reserved blocks; add EXTRA_MB slack
  ROOT_PART_MB=$(( ROOTFS_MB + ROOTFS_MB / 10 + EXTRA_MB ))
  # 1MiB alignment gap before first partition + boot + root
  IMAGE_SIZE_MB=$(( 1 + BOOT_SIZE_MB + ROOT_PART_MB ))
  # round up to multiple of 16 MiB
  IMAGE_SIZE_MB=$(( (IMAGE_SIZE_MB + 15) / 16 * 16 ))
fi

MIN_MB=$(( 1 + BOOT_SIZE_MB + 64 ))
[[ "$IMAGE_SIZE_MB" -ge "$MIN_MB" ]] || die "image size too small: ${IMAGE_SIZE_MB} MiB"

OUT_DIR=$(dirname "$OUT")
mkdir -p "$OUT_DIR"

echo "==> creating ${IMAGE_SIZE_MB} MiB image: $OUT"
rm -f "$OUT"
dd if=/dev/zero of="$OUT" bs=1M count="$IMAGE_SIZE_MB" status=progress

BOOT_END_MB=$(( 1 + BOOT_SIZE_MB ))

echo "==> partitioning (msdos: FAT32 + ext4)"
parted -s "$OUT" mklabel msdos
parted -s "$OUT" mkpart primary fat32 1MiB "${BOOT_END_MB}MiB"
parted -s "$OUT" mkpart primary ext4 "${BOOT_END_MB}MiB" 100%
parted -s "$OUT" set 1 boot on

cleanup() {
  set +e
  if [[ -n "${MNT_BOOT:-}" && -d "$MNT_BOOT" ]]; then
    umount "$MNT_BOOT" 2>/dev/null
  fi
  if [[ -n "${MNT_ROOT:-}" && -d "$MNT_ROOT" ]]; then
    umount "$MNT_ROOT" 2>/dev/null
  fi
  if [[ -n "${LOOP:-}" ]]; then
    losetup -d "$LOOP" 2>/dev/null
  fi
  [[ -n "${MNT_BOOT:-}" ]] && rmdir "$MNT_BOOT" 2>/dev/null
  [[ -n "${MNT_ROOT:-}" ]] && rmdir "$MNT_ROOT" 2>/dev/null
}
trap cleanup EXIT

echo "==> attaching loop device"
LOOP=$(losetup -Pf --show "$OUT")
# wait for partition nodes
for i in $(seq 1 50); do
  [[ -b "${LOOP}p1" && -b "${LOOP}p2" ]] && break
  sleep 0.1
done
[[ -b "${LOOP}p1" && -b "${LOOP}p2" ]] || die "loop partitions not ready under $LOOP"

echo "==> formatting"
mkfs.vfat -F 32 -n "$FS_LABEL_BOOT" "${LOOP}p1"
mkfs.ext4 -F -L "$FS_LABEL_ROOT" "${LOOP}p2"

MNT_BOOT=$(mktemp -d /tmp/mkwic-boot.XXXXXX)
MNT_ROOT=$(mktemp -d /tmp/mkwic-root.XXXXXX)

echo "==> copying boot -> FAT32"
mount "${LOOP}p1" "$MNT_BOOT"
# rsync -a "$BOOT_DIR"/ "$MNT_BOOT"/
rsync -a --no-owner --no-group --no-perms "$BOOT_DIR"/ "$MNT_BOOT"/

echo "==> copying rootfs -> ext4"
mount "${LOOP}p2" "$MNT_ROOT"
rsync -aHAX --info=progress2 "$ROOTFS_DIR"/ "$MNT_ROOT"/

sync
umount "$MNT_BOOT"
umount "$MNT_ROOT"
rmdir "$MNT_BOOT" "$MNT_ROOT"
MNT_BOOT=""; MNT_ROOT=""

losetup -d "$LOOP"
LOOP=""
trap - EXIT

echo "==> done: $OUT"
echo "    flash: sudo dd if=$OUT of=/dev/sdX bs=4M status=progress conv=fsync"
