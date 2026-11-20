#!/bin/sh

fail() {
    printf 'build.sh: %s\n' "$2" >&2
    exit "$1"
}

[ "$#" -eq 1 ] && [ -n "$1" ] || fail 2 'usage: sh build.sh SOURCE'

case "$1" in
    /*) source_file=$1 ;;
    *)  source_file=$PWD/$1 ;;
esac

source_dir=${source_file%/*}
[ -n "$source_dir" ] || source_dir=/
source_name=${source_file##*/}
[ -f "$source_file" ] && [ -r "$source_file" ] ||
    fail 3 "cannot read source file: $source_file"

case "$source_name" in
    *.c)   compiler=cc;       marker=// ;;
    *.cpp) compiler=c++;      marker=// ;;
    *.tex) compiler=pdflatex; marker=% ;;
    *)     fail 4 "unsupported source type: $source_name" ;;
esac

output_name=$(LC_ALL=C awk -v marker="$marker" '
    $0 ~ ("^[[:blank:]]*" marker "[[:blank:]]*Output:") {
        sub("^[[:blank:]]*" marker "[[:blank:]]*Output:[[:blank:]]*", "")
        sub(/\r$/, "")
        sub(/[[:blank:]]+$/, "")
        name = $0
        count++
    }
    END {
        if (count != 1 || name !~ /^[A-Za-z0-9_][A-Za-z0-9_.-]*$/)
            exit 1
        print name
    }
' "$source_file") || fail 5 'expected one Output: comment with a valid file name'

if [ "$compiler" = pdflatex ]; then
    case "$output_name" in
        *.pdf) ;;
        *) fail 5 'the LaTeX output name must end in .pdf' ;;
    esac
fi

destination=$source_dir/$output_name
[ "$output_name" != "$source_name" ] ||
    fail 9 'the output name matches the source file name'
[ ! -d "$destination" ] ||
    fail 9 "the destination is a directory: $destination"

for program in "$compiler" mktemp; do
    command -v "$program" >/dev/null 2>&1 ||
        fail 6 "command not found: $program"
done

build_dir=
cleanup() {
    status=$?
    trap - 0
    trap '' HUP INT QUIT PIPE TERM
    if [ -n "$build_dir" ] && ! rm -rf "$build_dir"; then
        printf 'build.sh: cannot remove %s\n' "$build_dir" >&2
        [ "$status" -ne 0 ] || status=10
    fi
    exit "$status"
}

trap 'cleanup' 0
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 131' QUIT
trap 'exit 141' PIPE
trap 'exit 143' TERM

temp_root=${TMPDIR:-/tmp}
case "$temp_root" in
    /*) ;;
    *) temp_root=$PWD/$temp_root ;;
esac
build_dir=$(mktemp -d "$temp_root/posix-build.XXXXXXXX") ||
    fail 7 "cannot create a temporary directory in: $temp_root"

cd "$build_dir" || fail 7 "cannot enter: $build_dir"
TMPDIR=$build_dir
TMP=$build_dir
TEMP=$build_dir
export TMPDIR TMP TEMP

case "$compiler" in
    cc|c++)
        "$compiler" "$source_file" -o ./artifact ||
            fail 8 "compilation failed: $source_name"
        artifact=./artifact
        ;;
    pdflatex)
        pdflatex -no-shell-escape -interaction=nonstopmode -halt-on-error \
            -jobname=artifact "$source_file" ||
            fail 8 "LaTeX compilation failed: $source_name"
        artifact=./artifact.pdf
        ;;
esac

[ -f "$artifact" ] || fail 8 'the compiler did not produce an output file'
mv -f "$artifact" "$destination" || fail 9 "cannot move output to: $destination"
printf 'Built %s\n' "$destination"
