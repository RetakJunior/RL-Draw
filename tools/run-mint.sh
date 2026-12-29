#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run a local build (or a supplied AppImage) without changing the normal profile.
set -euo pipefail
umask 077
root="$(cd -- "$(dirname -- "$0")/.." && pwd)"
binary="${1:-$root/build/bin/rldraw}"
if [[ ! -x "$binary" || ! -f "$binary" ]]; then
    echo "Çalıştırılabilir dosya bulunamadı: $binary" >&2
    echo 'Kullanım: bash tools/run-mint.sh /tam/yol/RL-Draw.AppImage' >&2
    exit 2
fi
state="${XDG_STATE_HOME:-$HOME/.local/state}/rldraw"
mkdir -p -- "$state"
log="$(mktemp "$state/startup.XXXXXXXX.log")"
echo "Açılış günlüğü: $log"
export RLDRAW_SOFTWARE=1 LIBGL_ALWAYS_SOFTWARE=1 QT_QUICK_BACKEND=software QT_WIDGETS_RHI=0
# Older builds read only kritadisplayrc. Isolate configuration and cache, but
# keep the original data directory so gallery entries and brushes remain visible.
export XDG_CONFIG_HOME="$state/recovery/config"
export XDG_CACHE_HOME="$state/recovery/cache"
mkdir -p -- "$XDG_CONFIG_HOME/rldraw" "$XDG_CACHE_HOME"
if [[ ! -e "$XDG_CONFIG_HOME/rldraw/kritadisplayrc" ]]; then
    printf '[General]\nOpenGLRenderer=none\n' > "$XDG_CONFIG_HOME/rldraw/kritadisplayrc"
fi
if [[ -n ${DISPLAY:-} && ${XDG_SESSION_TYPE:-x11} == x11 ]]; then
    export QT_QPA_PLATFORM=xcb QT_X11_NO_MITSHM=1
fi
{
    printf 'Session=%s Qt=%s\n' "${XDG_SESSION_TYPE:-unknown}" "${QT_QPA_PLATFORM:-auto}"
    "$binary"
} 2>&1 | tee "$log"
