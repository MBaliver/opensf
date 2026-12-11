#!/usr/bin/env bash
# One-time setup of the sandbox the ORIGINAL ShadowFlare runs in (see README.md).
#   setup.sh              builds $DIFFTEST_WORK/{game,pfx,seed} if missing
# Environment:
#   DIFFTEST_WORK   scratch dir (default /tmp/opensf-difftest)
#   SF_SRC          the installed game folder; only READ from (default: the Steam install)
# The real game folder and the Steam Proton prefix are never written.
set -eu
WORK=${DIFFTEST_WORK:-/tmp/opensf-difftest}
SRC=${SF_SRC:-$HOME/.local/share/Steam/steamapps/compatdata/2165907231/pfx/drive_c/Program Files (x86)/ShadowFlare}
[ -f "$SRC/ShadowFlare.exe.orig.bak" ] || { echo "setup: no ShadowFlare.exe.orig.bak in $SRC" >&2; exit 1; }
mkdir -p "$WORK"
G=$WORK/game
if [ ! -f "$G/ShadowFlare.exe" ]; then
  echo "setup: copying the game folder to $G"
  mkdir -p "$G/Save" "$G/Log" "$G/ScreenShot"
  # read-only data: reflink copies when the filesystem has them (cheap), else a plain copy
  for d in Character Map Player Scenario System Shaders; do cp -a --reflink=auto "$SRC/$d" "$G/"; done
  cp "$SRC"/*.dll "$SRC"/*.exe "$SRC/SFlare.Cfg" "$G/"
  # the installed exe, RKC_UPDIB.dll and RKC_DBFCONTROL.dll are widescreen-patched: take the .orig.bak
  for f in "$SRC"/*.orig.bak; do cp -f "$f" "$G/$(basename "$f" .orig.bak)"; done
  # no cnc-ddraw: DirectDraw is Wine's own
  rm -f "$G/ddraw.dll" "$G/ddraw.ini"
fi
# the save every scenario starts from (copied OUT of the real folder, never back)
mkdir -p "$WORK/seed"
cp -n "$SRC/Save/0000.Ssv" "$SRC/Save/0000.Bmp" "$WORK/seed/"
cp -n "$G/SFlare.Cfg" "$WORK/seed/SFlare.Cfg"
# OpenSF's side: symlinks to the same read-only data, its own Save, its own cwd (opensf-video.cfg)
O=$WORK/osf/game
mkdir -p "$O/Save" "$WORK/osf/cwd"
for d in Character Map Player Scenario System Shaders; do ln -sfn "$G/$d" "$O/$d"; done
# 640x480 window, sound 0, every OpenSF extra switch OFF (the original's behaviour); Display Darkness OFF:
# the original under Wine draws no darkness overlay (README, differences)
[ -f "$WORK/osf/cwd/opensf-video.cfg" ] || printf '0 0 1 0 0\n1 1 0 2 4 2 3 1 0 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0\n' > "$WORK/osf/cwd/opensf-video.cfg"
# the Wine prefix
if [ ! -d "$WORK/pfx/drive_c" ]; then
  echo "setup: creating the Wine prefix $WORK/pfx"
  XV=$(mktemp -d); Xvfb :99 -screen 0 1024x768x24 >"$XV/x.log" 2>&1 & XP=$!
  sleep 1
  env -u WAYLAND_DISPLAY DISPLAY=:99 WINEPREFIX="$WORK/pfx" WINEARCH=win64 WINEDEBUG=-all \
      WINEDLLOVERRIDES="mscoree,mshtml=d;winemenubuilder.exe=d" wineboot -i >/dev/null 2>&1 || true
  WINEPREFIX="$WORK/pfx" wineserver -k 2>/dev/null || true
  kill "$XP" 2>/dev/null || true
fi
echo "setup: done ($WORK)"
