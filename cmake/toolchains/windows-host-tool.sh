#!/bin/sh
# CMAKE_CROSSCOMPILING_EMULATOR of windows-clang-cl.cmake: a build step that would run a Windows build tool runs the Linux
# build of the same tool instead. $1 = the host tools folder, $2 = the Windows .exe, the rest = its arguments.
tools=$1
name=$(basename "$2" .exe)
shift 2
if [ ! -x "$tools/$name" ]; then
    echo "[MealKit] no Linux build of $name in $tools (build the project's Release configuration first)" >&2
    exit 1
fi
exec "$tools/$name" "$@"
