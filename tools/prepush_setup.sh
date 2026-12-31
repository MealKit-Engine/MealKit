#!/bin/bash
# Installs what tools/prepush.ps1 uses on Ubuntu 24.04 (a cloud session or a fresh PC): compilers, ccache, PowerShell, the X11/Wayland
# packages of the tools' windows, and for -Windows clang 19 (Microsoft's headers want 19 or newer), Wine and the Windows SDK.
#   bash tools/prepush_setup.sh            everything (about 4 minutes)
#   bash tools/prepush_setup.sh --linux    without the Windows part
# The Windows SDK is downloaded from Microsoft with xwin (aka.ms and download.visualstudio.microsoft.com); running this accepts its license.
set -euo pipefail
sudo=""; [ "$(id -u)" = 0 ] || sudo=sudo
export DEBIAN_FRONTEND=noninteractive
if ! command -v pwsh >/dev/null; then
    deb=$(mktemp --suffix=.deb)
    curl -fsSL --retry 3 -o "$deb" https://packages.microsoft.com/config/ubuntu/24.04/packages-microsoft-prod.deb
    $sudo dpkg -i "$deb" >/dev/null
    rm -f "$deb"
fi
$sudo apt-get update -qq
$sudo apt-get install -y -qq powershell ccache clang lld ninja-build cmake fonts-nanum \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libwayland-dev libdecor-0-dev libxkbcommon-dev \
    wayland-protocols libegl1-mesa-dev libgl1-mesa-dev libdbus-1-dev libudev-dev >/dev/null
bash "$(dirname "$0")/build_cache.sh" restore # what other machines compiled, where there is a shared folder
[ "${1:-}" = "--linux" ] && exit 0
$sudo apt-get install -y -qq clang-19 clang-tools-19 lld-19 llvm-19 wine wine64 >/dev/null
sdk="$HOME/.local/share/MealKit/tools/xwin/sdk" # where cmake/toolchains/windows-clang-cl.cmake looks
if [ ! -d "$sdk/crt/include" ]; then
    command -v cargo >/dev/null || $sudo apt-get install -y -qq cargo >/dev/null
    work=$(mktemp -d)
    cargo install xwin --version 0.10.0 --locked --quiet --root "$work"
    "$work/bin/xwin" --accept-license --cache-dir "$work/cache" splat --output "$sdk" >/dev/null
    rm -rf "$work"
fi
echo "Ready: pwsh -NoProfile -File tools/prepush.ps1 [-Repo <folder>] [-Windows]"
