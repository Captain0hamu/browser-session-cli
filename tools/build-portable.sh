#!/bin/sh
# Build using two clean, exact Git snapshots; ignored/untracked inputs never enter.
set -eu
umask 077
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
source=${SESHPEEK_SOURCE_DIR:-}
if [ "${1:-}" = --source ]; then source=${2:?Missing source path}; shift 2; fi
[ -n "$source" ] || { echo 'Set SESHPEEK_SOURCE_DIR or --source PATH' >&2; exit 2; }
source=$(CDPATH= cd -- "$source" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp/opencode}/bsess-portable.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
. "$repo/tools/stage-snapshots.sh"
stage_snapshots
cat "$work/provenance.txt" >&2
# git+file preserves exact revision metadata required by the portable provenance.
nix build "git+file://$repo?rev=$verification_revision#portable" \
    --override-input application "git+file://$source?rev=$application_revision" \
    --no-write-lock-file --no-link --print-out-paths "$@"
