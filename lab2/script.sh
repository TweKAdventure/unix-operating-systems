#!/bin/sh

fail() {
    printf 'lab2: %s\n' "$1" >&2
    exit 1
}

cleanup() {
    status=$?
    trap - 0
    trap '' HUP INT TERM
    if [ -n "$current" ]; then
        flock -x 9 && rm -f "$current" || status=1
    fi
    exit "$status"
}

data_dir=${DATA_DIR:-/data}
case "$data_dir" in
    /*) ;;
    *) fail 'DATA_DIR must be an absolute path' ;;
esac
[ -d "$data_dir" ] && [ -w "$data_dir" ] || fail "cannot write to $data_dir"
IFS= read -r container_id < /proc/sys/kernel/random/uuid ||
    fail 'cannot generate container identifier'

current=
sequence=0
# Keep the same lock file and descriptor for the whole run.
exec 9>>"$data_dir/.lab2.lock"
trap 'cleanup' 0
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

while :; do
    sequence=$((sequence + 1))
    flock -x 9 || fail 'cannot acquire creation lock'
    index=1
    while :; do
        case "$index" in
            ?)  name=00$index ;;
            ??) name=0$index ;;
            *)  name=$index ;;
        esac
        candidate=$data_dir/$name
        if [ ! -e "$candidate" ] && [ ! -L "$candidate" ]; then
            break
        fi
        index=$((index + 1))
    done

    current=$candidate
    printf '%s %s\n' "$container_id" "$sequence" > "$current" ||
        fail "cannot write $current"
    flock -u 9 || fail 'cannot release creation lock'
    printf 'create %s %s %s\n' "$container_id" "$sequence" "$name" ||
        fail 'cannot write creation log'

    sleep 1 9>&- || fail 'sleep failed'

    # Keep the name unavailable to other allocators until ownership is cleared.
    flock -x 9 || fail 'cannot acquire deletion lock'
    rm -f "$current" || fail "cannot remove $current"
    current=
    flock -u 9 || fail 'cannot release deletion lock'
    printf 'delete %s %s %s\n' "$container_id" "$sequence" "$name" ||
        fail 'cannot write deletion log'

    sleep 1 9>&- || fail 'sleep failed'
done
