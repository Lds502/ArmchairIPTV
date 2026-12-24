#!/usr/bin/env bash
# Runs one of the scripts in this folder inside an Ubuntu 22.04 system (a "chroot" kept in ~/.cache/armchair-jammy), so what is built there
# only needs glibc 2.35, and so runs on Ubuntu 22.04 and anything newer. No Docker or Podman needed.
#
#   bash tools/jammy/run.sh step_a.sh
#
# Needs one of: systemd-nspawn (uses sudo) or bubblewrap (bwrap, no sudo). Needs internet the first time (about 1 GB of downloads).
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
here="$(cd "$(dirname "$0")" && pwd)"
src="$(dirname "$(dirname "$here")")"
script="${1:?name a script from tools/jammy, e.g. step_a.sh}"; shift || true
[ -f "$here/$script" ] || { echo "No $here/$script"; exit 1; }
cache="${XDG_CACHE_HOME:-$HOME/.cache}/armchair-jammy"
root="$cache/rootfs"; work="$cache/work"
out="${ARMCHAIR_OUT:-$(dirname "$src")}"
mkdir -p "$cache" "$work" "$out"

if command -v systemd-nspawn >/dev/null && command -v sudo >/dev/null; then mode=nspawn
elif command -v bwrap >/dev/null; then mode=bwrap
else echo "Neither systemd-nspawn nor bwrap (bubblewrap) is installed. Install one (Arch: pacman -S bubblewrap; Fedora: dnf install bubblewrap)."; exit 1; fi
echo "== using $mode"

if [ ! -x "$root/bin/bash" ]; then
  tarball="$cache/ubuntu-base-22.04-amd64.tar.gz"
  if [ ! -s "$tarball" ]; then
    echo "== downloading the Ubuntu 22.04 base system"
    ok=""
    for v in 22.04.5 22.04.4 22.04.3; do
      if curl -fL --retry 3 -o "$tarball.part" "https://cdimage.ubuntu.com/ubuntu-base/releases/22.04/release/ubuntu-base-$v-base-amd64.tar.gz"; then mv "$tarball.part" "$tarball"; ok=1; break; fi
    done
    [ -n "$ok" ] || { echo "Could not download ubuntu-base 22.04 from cdimage.ubuntu.com"; exit 1; }
  fi
  echo "== unpacking it"
  if [ "$mode" = nspawn ]; then sudo mkdir -p "$root"; sudo tar -xpf "$tarball" -C "$root" --exclude='dev/*'
  else mkdir -p "$root"; tar -xpf "$tarball" -C "$root" --exclude='dev/*'; fi
fi

owner="$(id -u):$(id -g)"
echo "== running $script"
if [ "$mode" = nspawn ]; then
  sudo systemd-nspawn -q -D "$root" --bind-ro="$src:/src" --bind="$work:/work" --bind="$out:/out" \
    --setenv=OWNER="$owner" --setenv=HOME=/root --setenv=FORCE="${FORCE:-}" --setenv=CLEAN="${CLEAN:-}" /bin/bash "/src/tools/jammy/$script" "$@"
else
  rm -f "$root/etc/resolv.conf"; : > "$root/etc/resolv.conf"
  bwrap --bind "$root" / --dev /dev --proc /proc --tmpfs /tmp --ro-bind "$src" /src --bind "$work" /work --bind "$out" /out \
    --ro-bind /etc/resolv.conf /etc/resolv.conf --unshare-user --uid 0 --gid 0 --share-net \
    --setenv HOME /root --setenv OWNER 0:0 --setenv FORCE "${FORCE:-}" --setenv CLEAN "${CLEAN:-}" --setenv PATH /usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
    /bin/bash "/src/tools/jammy/$script" "$@"
fi
