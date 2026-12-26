#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
packages=(
    base-devel cmake ninja clang rsync patch gettext python sqlite pkgconf
    qt6-base qt6-declarative qt6-svg qt6-5compat qt6-shadertools
    extra-cmake-modules kconfig kcoreaddons kwidgetsaddons kguiaddons
    kitemviews kcompletion kcolorscheme ki18n boost eigen xsimd
    quazip-qt6 immer zug lager wayland-protocols libxi libxkbcommon
    libxcb libx11 mesa freetype2 harfbuzz fribidi fontconfig libunibreak
    libpng gsl librsvg zlib exiv2 lcms2 libtiff libjpeg-turbo fftw openexr libwebp
)
if pacman -T "${packages[@]}" >/dev/null; then
    echo 'Gerekli paketler kurulu.'
    exit 0
fi
if [[ $EUID -ne 0 ]]; then exec sudo bash "$0"; fi
config=/etc/pacman.conf
# An optional local repository can have no sync database on this host.
if [[ ! -e /var/lib/pacman/sync/openai-chatgpt.db ]] &&
   grep -q '^Include = /etc/pacman.d/openai-chatgpt.conf$' "$config"; then
    config=$(mktemp)
    trap 'unlink "$config"' EXIT
    sed '\|^Include = /etc/pacman.d/openai-chatgpt.conf$|d' /etc/pacman.conf > "$config"
fi
pacman --config "$config" -S --needed "${packages[@]}"
