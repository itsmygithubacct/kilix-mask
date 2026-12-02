#!/bin/sh
set -eu
bin=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$bin" --size 64x64 --render "$tmp/small.ppm"
test -s "$tmp/small.ppm"
for args in '--cell 2cells' '--cap invalid' '--cap 999999999999999999999999'; do
    if "$bin" --size 256x256 $args --render "$tmp/bad.ppm"; then exit 1; fi
done

if "$bin" --size 256x256 --marks "$tmp" --render "$tmp/out.ppm"; then exit 1; fi
if "$bin" --size 256x256 2>"$tmp/error"; then exit 1; fi
grep -q 'output mask path' "$tmp/error"
