#!/bin/sh
# Source this helper after setting repo, source and work. Only committed trees.
stage_snapshots() {
    for role in application verification; do
        if [ "$role" = application ]; then input=$source; else input=$repo; fi
        revision=$(git -C "$input" rev-parse --verify HEAD)
        if [ "$role" = application ]; then application_revision=$revision; else verification_revision=$revision; fi
        [ "$(git -C "$input" rev-parse --show-toplevel)" = "$input" ] || {
            echo 'Snapshot input must be a Git checkout root' >&2; return 1;
        }
        [ -z "$(git -C "$input" status --porcelain --untracked-files=normal)" ] || {
            echo "Refusing dirty $role checkout; commit the exact gate inputs first" >&2; return 1;
        }
        mkdir "$work/$role"
        git -C "$input" archive --format=tar "$revision" > "$work/$role.tar"
        tar -C "$work/$role" -xf "$work/$role.tar"
        printf '%s_revision=%s\n' "$role" "$revision" >> "$work/provenance.txt"
        (cd "$work/$role" && find . -type f -print0 | sort -z | xargs -0 sha256sum) > "$work/$role-sha256.txt"
    done
}
