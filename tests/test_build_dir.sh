#!/bin/sh
# The suite in a fresh tree with a non-default BUILD_DIR must pass and
# must write nothing to build/: fixtures follow the selected directory.
set -eu
root=$(pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for path in *; do
	case "$path" in build|tests) ;; *) ln -s "$root/$path" "$work/$path" ;; esac
done
cp -R tests "$work/tests"
make --no-print-directory -C "$work" BUILD_DIR=out KMASK_FRESH_TREE=1 test \
	>"$work/test.log" 2>&1 || { tail -30 "$work/test.log" >&2; exit 1; }
if test -e "$work/build"; then
	echo 'the suite wrote to build/ with BUILD_DIR=out' >&2
	find "$work/build" >&2
	exit 1
fi
