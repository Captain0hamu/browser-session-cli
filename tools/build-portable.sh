#!/bin/sh
# Stage only Git-visible project files; never copy ignored browser/export data.
set -eu
umask 077
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/bsess-portable.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir "$work/source"
git -C "$repo" ls-files -z --cached --others --exclude-standard > "$work/files"
tar -C "$repo" --null --verbatim-files-from -T "$work/files" -cf "$work/source.tar"
tar -C "$work/source" -xf "$work/source.tar"
nix build "path:$work/source#portable" --no-link --print-out-paths "$@"
