#!/bin/sh
# Runs a Windows test program under Wine (CMAKE_CROSSCOMPILING_EMULATOR of tools/prepush.ps1 -Windows).
# A clean environment: Wine 9 crashes at start when the environment is very large, as in some cloud sessions.
exec env -i HOME="$HOME" PATH="$PATH" WINEDEBUG=-all WINEPREFIX="${WINEPREFIX:-$HOME/.wine}" wine "$@"
