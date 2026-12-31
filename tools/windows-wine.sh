#!/bin/sh
# Runs a Windows test program under Wine (CMAKE_CROSSCOMPILING_EMULATOR of tools/prepush.ps1 -Windows).
# UTF-8, or file names outside ASCII fail. A clean environment: Wine 9 crashes at start when the environment is very large, as in some cloud sessions.
exec env -i LC_ALL=C.UTF-8 HOME="$HOME" PATH="$PATH" WINEDEBUG=-all WINEPREFIX="${WINEPREFIX:-$HOME/.wine}" wine "$@"
