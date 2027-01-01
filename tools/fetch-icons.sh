#!/usr/bin/env bash
# Fetch authoritative button icons from oclero/qlementine-icons (MIT).
# Mirrors tools/fetch-icons.ps1 — see that file for the full contract.
set -euo pipefail

UPSTREAM_URL="${1:-https://github.com/oclero/qlementine-icons.git}"
BRANCH="${2:-master}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
THIRD_PARTY="$REPO_ROOT/third_party/qlementine-icons"
ICONS_DIR="$REPO_ROOT/assets/icons"

declare -A ICON_MAP=(
  [connect]="*connect* *link* *plug*"
  [disconnect]="*disconnect* *unlink* *link-break*"
  [serial]="*serial* *uart* *terminal* *console* cpu.svg"
  [refresh]="*refresh* *reload* *update*"
  [clear]="*clear* *eraser*"
  [trash]="*trash* *delete*"
  [save]="*save* *floppy*"
  [search]="*search* *find* *magnifier*"
  [filter]="*filter* *funnel*"
  [send]="*send* *paper-plane*"
  [pause]="*pause*"
  [play]="*play*"
  [stop]="*stop*"
  [settings]="*settings* *gear* *cog*"
  [info]="*info*"
  [usb]="*usb*"
  [folder-open]="*folder-open*"
  [calculator]="*calculator*"
)

command -v git >/dev/null || { echo "git is required" >&2; exit 1; }

if [ -d "$THIRD_PARTY/.git" ]; then
  echo "-- Updating existing third_party/qlementine-icons ..."
  git -C "$THIRD_PARTY" fetch --depth 1 origin "$BRANCH"
  git -C "$THIRD_PARTY" checkout "$BRANCH"
  git -C "$THIRD_PARTY" reset --hard "origin/$BRANCH"
else
  echo "-- Cloning qlementine-icons (shallow) ..."
  mkdir -p "$(dirname "$THIRD_PARTY")"
  git clone --depth 1 --branch "$BRANCH" "$UPSTREAM_URL" "$THIRD_PARTY"
fi

ok=0; total=0; missed=""
for logical in "${!ICON_MAP[@]}"; do
  total=$((total+1))
  # Shortest basename wins (exact names beat qualified variants);
  # alphabetical tiebreak keeps "filter.svg" ahead of "funnel.svg".
  found=$(for pat in ${ICON_MAP[$logical]}; do
    find "$THIRD_PARTY" -iname "$pat" 2>/dev/null
  done | awk -F/ '{ print length($NF), $NF, $0 }' | sort -k1,1n -k2,2 | cut -d' ' -f3- | head -1)
  if [ -n "$found" ]; then
    cp -f "$found" "$ICONS_DIR/$logical.svg"
    echo "ok  $logical <- $(basename "$found")"
    ok=$((ok+1))
  else
    echo "miss $logical: keeping fallback" >&2
    missed="$missed $logical"
  fi
done
echo "-- $ok/$total icons refreshed from upstream."
[ -n "$missed" ] && echo "   Missing:$missed (fallbacks retained)"
echo "Upstream license: MIT (oclero/qlementine-icons)."
