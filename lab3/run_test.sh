#!/bin/sh
set -eu

program=${1:-./dedup}
test_dir=$(mktemp -d /tmp/unix-lab3.XXXXXXXX)
trap 'rm -rf "$test_dir"' 0
trap 'exit 130' INT
trap 'exit 143' TERM

mkdir "$test_dir/sub dir"
printf 'UNIX\n' > "$test_dir/first.txt"
cp "$test_dir/first.txt" "$test_dir/second.txt"
cp "$test_dir/first.txt" "$test_dir/sub dir/third.txt"
printf 'LINUX\n' > "$test_dir/unique.txt"
ln -s first.txt "$test_dir/symlink"

printf '%s\n' 'Before:'
ls -li "$test_dir"/*.txt "$test_dir/sub dir/third.txt"

"$program" "$test_dir"

printf '%s\n' 'After:'
ls -li "$test_dir"/*.txt "$test_dir/sub dir/third.txt"

first=$(stat -c '%d:%i' "$test_dir/first.txt")
test "$first" = "$(stat -c '%d:%i' "$test_dir/second.txt")"
test "$first" = "$(stat -c '%d:%i' "$test_dir/sub dir/third.txt")"
test "$first" != "$(stat -c '%d:%i' "$test_dir/unique.txt")"
test "$(stat -c '%h' "$test_dir/first.txt")" -eq 3
test "$(cat "$test_dir/unique.txt")" = LINUX
test "$(cat "$test_dir/second.txt")" = UNIX
test -L "$test_dir/symlink"

second_run=$("$program" "$test_dir")
printf '%s\n' "$second_run"
printf '%s\n' "$second_run" | grep -Fxq 'Files replaced: 0'
printf '%s\n' 'All checks passed.'