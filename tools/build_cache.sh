#!/bin/bash
# Shares compiled objects between machines (cloud sessions, a second PC) through a shared folder, so a fresh machine doesn't compile what
# another one already did. ccache does the caching (cmake/MealKit.cmake); this moves its files around.
#   bash tools/build_cache.sh restore   takes the packs in the shared folder that this machine hasn't taken yet
#   bash tools/build_cache.sh save      adds a pack with the objects here that no pack has
#   bash tools/build_cache.sh auto      save, only when enough was compiled here since the last save (what the build scripts run)
#   bash tools/build_cache.sh status
# The shared folder: MEALKIT_SHARED_CACHE, or /mnt/project-files/build-cache where that exists. Without one every command does nothing.
# Packs are never changed, only added and, after some days, deleted: machines can't overwrite each other's work, and each reads only what is new.
# A cache only ever saves time, so every problem here ends with exit code 0 and a line that says so.
set -uo pipefail
command="${1:-status}"
shared="${MEALKIT_SHARED_CACHE:-/mnt/project-files/build-cache}"
[ -d "$shared/" ] || { [ "$command" = status ] && echo "build cache: no shared folder ($shared)"; exit 0; }
command -v ccache >/dev/null || { echo "build cache: ccache isn't installed (tools/prepush_setup.sh)"; exit 0; }
export local_dir; local_dir="$(ccache -k cache_dir)"
packs="$shared/packs-$(uname -m)"
export lists="$local_dir/mealkit-packs" # <pack>.list: what a pack holds, for each one taken or made here
saved="$local_dir/mealkit-saved"        # objects compiled here at the last save
days=2                                  # a pack is deleted after this; objects used since then go into a new one with the next save
min_new=20                              # auto: how many new objects are worth a save
max_bytes=$((300 * 1024 * 1024))        # of one pack: the shared folder of cloud sessions refuses files over 500 MB

misses() { ccache --print-stats | awk '$1 == "cache_miss" { print $2 }'; }

# "<size> <name>" of the files given on stdin (paths in the cache folder). ccache moves files between folder levels, so the name leaves
# the slashes out; a manifest that grew is a new file
keys() { (cd "$local_dir" && xargs -r -d '\n' stat -c '%s %n' 2>/dev/null | awk '{ n = $2; gsub(/[.\/]/, "", n); print $1, n }'); }
export -f keys

take() { # one pack; its list is written last, so one that failed is tried again next time
    local name; name="$(basename "$1" .tar)"
    # Files are named by the hash of what they were made from: the same name is the same content. Newer ones here stay
    if tar -xf "$1" -C "$local_dir" --keep-newer-files 2>/dev/null; then
        tar -tvf "$1" 2>/dev/null | awk '{ n = $NF; gsub(/[.\/]/, "", n); print $3, n }' > "$lists/$name.list"
        echo taken
    fi
}
export -f take

restore() {
    mkdir -p "$lists" "$packs"
    local new=() p count
    for p in "$packs"/*.tar; do
        [ -f "$p" ] && [ ! -f "$lists/$(basename "$p" .tar).list" ] && new+=("$p")
    done
    [ ${#new[@]} -eq 0 ] && return
    count="$(printf '%s\n' "${new[@]}" | xargs -d '\n' -P 8 -I{} bash -c 'take "$1"' _ {} | wc -l)"
    ccache --cleanup >/dev/null # counts the new files
    echo "build cache: took $count of ${#new[@]} new packs of shared objects"
}

save() {
    mkdir -p "$lists" "$packs"
    # One at a time on this machine
    exec 9>"$local_dir/mealkit-save.lock"
    flock -n 9 || return
    restore
    # Old packs, and what an interrupted save left. The single file is what this script wrote on 2026-12-31
    find "$packs/" -maxdepth 1 -name '*.tar' -mmin +$((days * 1440)) -delete 2>/dev/null
    find "$shared/" "$packs/" -maxdepth 1 \( -name '.*.tmp' -mmin +60 -o -name "ccache-*.tar" -mmin +$((days * 1440)) \) -delete 2>/dev/null
    local l work made=0 base batch
    for l in "$lists"/*.list; do
        [ -f "$l" ] && [ ! -f "$packs/$(basename "$l" .list).tar" ] && rm -f "$l"
    done
    ccache --evict-older-than "${days}d" >/dev/null
    work="$(mktemp -d)"
    # stats, locks and this script's own notes stay here
    (cd "$local_dir" && find . -type f -path './?/?/*' ! -name stats ! -name '*.lock' ! -name '*.tmp.*') > "$work/all"
    cat "$lists"/*.list 2>/dev/null > "$work/known"
    (cd "$local_dir" && xargs -r -d '\n' stat -c '%s %n' < "$work/all" 2>/dev/null) |
        awk -v max="$max_bytes" -v out="$work/batch" 'FILENAME != "-" { known[$1 " " $2] = 1; next }
            { n = $2; gsub(/[.\/]/, "", n); if (($1 " " n) in known) next
              if (size + $1 > max) { size = 0; batch++ } size += $1 + 1024; print $2 > (out (batch + 0)) }' "$work/known" -
    base="$(date +%s)-$$-$RANDOM"
    for batch in "$work"/batch*; do
        [ -f "$batch" ] || continue
        local name="$base-$(basename "$batch")" temp
        temp="$packs/.$name.tmp"
        if tar -cf "$temp" -C "$local_dir" -T "$batch" 2>/dev/null && mv -f "$temp" "$packs/$name.tar"; then
            keys < "$batch" > "$lists/$name.list"
            made=$((made + $(wc -l < "$batch")))
        else
            rm -f "$temp"
            echo "build cache: could not write $packs/$name.tar"
        fi
    done
    rm -rf "$work"
    misses > "$saved"
    [ "$made" -gt 0 ] && echo "build cache: shared $made files"
}

case "$command" in
    restore) restore ;;
    save) save ;;
    auto)
        now="$(misses)"; before="$(cat "$saved" 2>/dev/null || echo 0)"
        [ "$now" -lt "$before" ] && before=0 # the counters were reset (ccache -z)
        [ $((now - before)) -ge "$min_new" ] && save ;;
    status)
        echo "build cache: $(ls "$packs/" 2>/dev/null | wc -l) packs, $(du -sh "$packs/" 2>/dev/null | cut -f1) in $packs; taken $(ls "$lists" 2>/dev/null | grep -c '\.list$');" \
            "here $(du -sh "$local_dir" 2>/dev/null | cut -f1), compiled here $(misses)" ;;
    *) echo "usage: tools/build_cache.sh restore|save|auto|status"; exit 1 ;;
esac
exit 0
