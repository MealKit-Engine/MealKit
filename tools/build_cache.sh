#!/bin/bash
# Shares compiled objects between machines (cloud sessions, a second PC) through one packed file in a shared folder, so a fresh machine
# doesn't compile what another one already did. ccache does the caching (cmake/MealKit.cmake); this moves its folder around.
#   bash tools/build_cache.sh restore   takes what the shared folder has and this machine lacks (nothing to do when it is already here)
#   bash tools/build_cache.sh save      adds this machine's objects to the shared file
#   bash tools/build_cache.sh auto      save, only when enough was compiled here since the last save (what the build scripts run)
#   bash tools/build_cache.sh status
# The shared folder: MEALKIT_SHARED_CACHE, or /mnt/project-files/build-cache where that exists. Without one every command does nothing.
# A cache only ever saves time, so every problem here ends with exit code 0 and a line that says so.
set -uo pipefail
command="${1:-status}"
shared="${MEALKIT_SHARED_CACHE:-/mnt/project-files/build-cache}"
[ -d "$shared/" ] || { [ "$command" = status ] && echo "build cache: no shared folder ($shared)"; exit 0; }
command -v ccache >/dev/null || { echo "build cache: ccache isn't installed (tools/prepush_setup.sh)"; exit 0; }
local_dir="$(ccache -k cache_dir)"
pack="$shared/ccache-$(uname -m).tar"
restored="$local_dir/mealkit-restored" # name and time of the pack last taken
saved="$local_dir/mealkit-saved"       # objects compiled here at the last save
days=7                                 # objects nobody used for this long leave the shared file
min_new=20                             # auto: how many new objects are worth a save

misses() { ccache --print-stats | awk '$1 == "cache_miss" { print $2 }'; }
stamp() { stat -c '%s %Y' "$pack" 2>/dev/null; }

restore() {
    [ -f "$pack" ] || { echo "build cache: nothing shared yet"; return; }
    local now; now="$(stamp)"
    [ -f "$restored" ] && [ "$(cat "$restored")" = "$now" ] && return
    mkdir -p "$local_dir"
    # Object files are named by the hash of what they were made from: the same name is the same content. Newer ones here stay
    if tar -xf "$pack" -C "$local_dir" --keep-newer-files 2>/dev/null; then
        echo "$now" > "$restored"
        ccache --cleanup >/dev/null # counts the new files
        echo "build cache: took the shared objects ($(du -h "$pack" | cut -f1))"
    else
        echo "build cache: could not read $pack, building without it"
    fi
}

save() {
    # One at a time on this machine; between machines the last one wins, and what it overwrote comes back with that machine's next save
    exec 9>"$local_dir/mealkit-save.lock"
    flock -n 9 || return
    restore
    ccache --evict-older-than "${days}d" >/dev/null
    local temp="$shared/.ccache-$(hostname)-$$.tmp"
    # stats, locks and this script's own notes stay here
    if (cd "$local_dir" && find . -type f -path './?/?/*' ! -name stats ! -name '*.lock' ! -name '*.tmp.*' -print0 | tar -cf "$temp" --null -T -) 2>/dev/null && mv -f "$temp" "$pack"; then
        stamp > "$restored"
        misses > "$saved"
        echo "build cache: shared this machine's objects ($(du -h "$pack" | cut -f1))"
    else
        rm -f "$temp"
        echo "build cache: could not write $pack"
    fi
}

case "$command" in
    restore) restore ;;
    save) save ;;
    auto)
        now="$(misses)"; before="$(cat "$saved" 2>/dev/null || echo 0)"
        [ "$now" -lt "$before" ] && before=0 # the counters were reset (ccache -z)
        [ $((now - before)) -ge "$min_new" ] && save ;;
    status) echo "build cache: $pack $(stamp | awk '{ printf "%d MB", $1 / 1048576 }'), here $(du -sh "$local_dir" 2>/dev/null | cut -f1), compiled here $(misses)" ;;
    *) echo "usage: tools/build_cache.sh restore|save|auto|status"; exit 1 ;;
esac
exit 0
