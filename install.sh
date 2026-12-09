#!/bin/sh
# Generated from install.sh.in and release.json; do not edit install.sh directly.
# Checksums detect corruption; unsigned same-origin checksums are not signatures.
set -eu
umask 077
NAME='seshpeek'
LEGACY='bsess'
DEFAULT_VERSION='0.3.0'
REPOSITORY='Captain0hamu/seshpeek'
die() { echo "$NAME installer: $*" >&2; exit 1; }
usage() {
    echo "Usage: sh install.sh [--prefix PATH] [--version X.Y.Z] [--dry-run]"
    echo "                     [--update | --rollback | --uninstall] [--artifact-dir PATH]"
    echo "Supported target: linux-x86_64. No sudo, shell or browser configuration changes."
}
prefix=${HOME:?HOME must be set}/.local
version=$DEFAULT_VERSION
mode=install
dry=no
artifact_dir=
while [ "$#" -gt 0 ]; do
    case $1 in
        --prefix|--version|--artifact-dir)
            option=$1; shift
            [ "$#" -gt 0 ] || die "Missing value for $option"
            case $option in --prefix) prefix=$1;; --version) version=$1;; --artifact-dir) artifact_dir=$1;; esac;;
        --update|--rollback|--uninstall)
            [ "$mode" = install ] || die 'Choose only one lifecycle operation'
            mode=${1#--};;
        --dry-run) dry=yes;;
        --help|-h) usage; exit 0;;
        *) die "Unknown option: $1";;
    esac
    shift
done
while [ "$prefix" != / ] && [ "${prefix%/}" != "$prefix" ]; do prefix=${prefix%/}; done
while [ -n "$artifact_dir" ] && [ "$artifact_dir" != / ] && [ "${artifact_dir%/}" != "$artifact_dir" ]; do artifact_dir=${artifact_dir%/}; done
valid_version() {
    case $1 in ''|*[!0-9.]*|.*|*.|*..*) return 1;; esac
    oldifs=$IFS; IFS=.; set -- $1; IFS=$oldifs
    [ "$#" -eq 3 ]
}
valid_version "$version" || die 'Version must be a fixed numeric X.Y.Z'
for cmd in uname id stat dirname mkdir rmdir mktemp mv cp chmod ln readlink rm cmp cat; do
    command -v "$cmd" >/dev/null 2>&1 || die "Missing dependency: $cmd"
done
if command -v sha256sum >/dev/null 2>&1; then hash_tool=sha256sum
elif command -v shasum >/dev/null 2>&1; then hash_tool=shasum
else die 'Missing dependency: sha256sum or shasum'; fi
hash() {
    if [ "$hash_tool" = sha256sum ]; then sha256sum "$1"; else shasum -a 256 "$1"; fi
}
digest() { result=$(hash "$1") || die 'Hash command failed'; echo "${result%% *}"; }
target=$(uname -s)-$(uname -m)
[ "$target" = Linux-x86_64 ] || die "Unsupported target: $target (supported: linux-x86_64)"
uid=$(id -u)
# Reject symlinks in every component, foreign owners and writable non-sticky ancestors.
# No privilege boundary against a malicious process running as this same user is claimed.
safe_path() {
    case $1 in /*) ;; *) die 'Paths must be absolute';; esac
    case $1 in *'
'*|*'\'*|*'/../'*|*/..|*'/./'*|*/.|*'//'*) die 'Unsafe path';; esac
    check=$1
    while :; do
        [ ! -L "$check" ] || die "Symlink path refused: $check"
        if [ -e "$check" ]; then
            [ -d "$check" ] || die "Not a directory: $check"
            owner=$(stat -c %u "$check")
            [ "$owner" = "$uid" ] || [ "$owner" = 0 ] || die "Untrusted directory owner: $check"
            perms=$(stat -c %a "$check")
            # Sticky shared directories (e.g. /tmp) protect owned children.
            case $perms in 1???|3???|5???|7???) ;;
                *) bits=$((0$perms & 0022)); [ "$bits" -eq 0 ] || die "Writable untrusted directory: $check";; esac
        fi
        [ "$check" != / ] || break
        check=$(dirname "$check")
    done
}
safe_path "$prefix"
if [ -n "$artifact_dir" ]; then safe_path "$artifact_dir"; fi
root=$prefix/share/$NAME
safe_path "$root"
safe_path "$prefix/bin"
asset=$NAME-$version-linux-x86_64
url=https://github.com/$REPOSITORY/releases/download/v$version
stage=
locked=no
cleanup_stage() {
    if [ -n "$stage" ] && [ -d "$stage" ] && [ ! -L "$stage" ]; then
        for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION MANIFEST SHA256SUMS next; do rm -f "$stage/$f"; done
        rmdir "$stage" 2>/dev/null || :
    fi
}
cleanup() {
    cleanup_stage
    if [ "$locked" = yes ]; then rmdir "$root/.lock" 2>/dev/null || :; fi
    if [ "$existing" = no ] && [ ! -e "$root/current" ] && [ ! -L "$root/current" ]; then rmdir "$root" 2>/dev/null || :; fi
}
trap cleanup 0
trap 'exit 1' HUP INT TERM
pointer() {
    [ -L "$root/$1" ] || die "Missing owned $1 pointer"
    value=$(readlink "$root/$1")
    case $value in v*) valid_version "${value#v}" || die 'Invalid version pointer';; *) die 'Invalid version pointer';; esac
    echo "$value"
}
verify_generation() {
    gen=$root/$1
    [ -d "$gen" ] && [ ! -L "$gen" ] || die 'Invalid owned version directory'
    [ "$(stat -c %u "$gen")" = "$uid" ] || die 'Foreign owned version directory'
    count=0
    for file in "$gen"/* "$gen"/.[!.]* "$gen"/..?*; do
        [ -e "$file" ] || [ -L "$file" ] || continue
        case ${file##*/} in "$NAME"|LICENSE|THIRD_PARTY_NOTICES|VERSION|MANIFEST) ;; *) die "Foreign file in owned version: $file";; esac
        [ -f "$file" ] && [ ! -L "$file" ] || die 'Invalid owned file type'
        [ "$(stat -c %u "$file")" = "$uid" ] || die 'Foreign owned file'
        [ "$(stat -c %h "$file")" = 1 ] || die 'Hardlinked owned file refused'
        count=$((count + 1))
    done
    [ "$count" -eq 5 ] || die 'Incomplete owned version'
    expected_version=${1#v}
    [ "$(cat "$gen/VERSION")" = "$expected_version" ] || die 'Modified version record'
    # Fixed ordered manifest: never source, eval, or execute manifest content.
    { for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION; do printf '%s  %s\n' "$(digest "$gen/$f")" "$f"; done; } > "$stage/MANIFEST"
    cmp -s "$stage/MANIFEST" "$gen/MANIFEST" || die 'Modified owned files; refusing operation'
}
remove_generation() {
    for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION MANIFEST; do rm "$root/$1/$f"; done
    rmdir "$root/$1"
}
verify_aliases() {
    for alias in "$NAME" "$LEGACY"; do
        path=$prefix/bin/$alias
        [ -L "$path" ] || die "Foreign or missing executable: $path"
        [ "$(readlink "$path")" = "../share/$NAME/current/$NAME" ] || die "Foreign executable symlink: $path"
    done
}
existing=no
if [ -e "$root" ]; then
    [ "$(stat -c %u "$root")" = "$uid" ] && [ "$(stat -c %a "$root")" = 700 ] || die 'Install state must be private and user-owned'
    existing=yes
fi
if [ "$existing" = no ]; then
    [ "$mode" = install ] || die 'No owned installation found'
    for alias in "$NAME" "$LEGACY"; do
        [ ! -e "$prefix/bin/$alias" ] && [ ! -L "$prefix/bin/$alias" ] || die 'Refusing to overwrite foreign executable'
    done
else
    [ "$mode" != install ] || die 'Already installed; use --update explicitly'
    verify_aliases
fi
if [ "$dry" = yes ]; then
    echo "Dry run: $mode $NAME $version for linux-x86_64 in $prefix"
    echo "Fixed release URL: $url/$asset"
    echo 'Unsigned SHA256SUMS verifies integrity, not signer authenticity.'
    exit 0
fi
if [ "$mode" = install ] || [ "$mode" = update ]; then
    if [ -z "$artifact_dir" ]; then command -v curl >/dev/null 2>&1 || die 'Missing dependency: curl'; fi
fi
mkdir -p "$prefix/bin" "$prefix/share"
if [ "$existing" = no ]; then mkdir "$root"; fi
mkdir "$root/.lock" || die 'Installation locked; inspect stale lock before retrying'
locked=yes
stage=$(mktemp -d "$root/.stage.XXXXXXXX")
current=
previous=
if [ "$existing" = yes ]; then
    current=$(pointer current)
    verify_generation "$current"
    if [ -e "$root/previous" ] || [ -L "$root/previous" ]; then previous=$(pointer previous); verify_generation "$previous"; fi
    [ "$current" != "$previous" ] || die 'Duplicate version pointers'
    for entry in "$root"/* "$root"/.[!.]* "$root"/..?*; do
        [ -e "$entry" ] || [ -L "$entry" ] || continue
        case ${entry##*/} in current|previous|.lock|"${stage##*/}"|"$current"|"$previous") ;; *) die "Foreign installation entry: $entry";; esac
    done
fi
switch_pointer() {
    ln -s "$2" "$stage/next"
    # GNU/Linux mv -T replaces the link itself, never follows a directory symlink.
    mv -Tf "$stage/next" "$root/$1"
}
case $mode in
    uninstall)
        verify_aliases
        for alias in "$NAME" "$LEGACY"; do rm "$prefix/bin/$alias"; done
        rm "$root/current"
        remove_generation "$current"
        if [ -n "$previous" ]; then rm "$root/previous"; remove_generation "$previous"; fi
        cleanup; stage=; locked=no
        rmdir "$root"
        echo "Uninstalled owned $NAME files; runtime and browser data untouched."
        exit 0;;
    rollback)
        [ -n "$previous" ] || die 'No previous owned version available'
        switch_pointer current "$previous"
        switch_pointer previous "$current"
        echo "Rolled back to ${previous#v}"
        exit 0;;
esac
[ ! -e "$root/v$version" ] && [ ! -L "$root/v$version" ] || die 'Version already retained; use --rollback or choose a new version'
fetch() {
    if [ -n "$artifact_dir" ]; then
        source=$artifact_dir/$1
        [ -f "$source" ] && [ ! -L "$source" ] || die "Missing or unsafe local asset: $1"
        [ "$(stat -c %h "$source")" = 1 ] || die 'Hardlinked local asset refused'
        cp "$source" "$2"
    else
        curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --tlsv1.2 --output "$2" "$url/$1" || die "HTTPS download failed: $1"
    fi
}
fetch SHA256SUMS "$stage/SHA256SUMS"
verify_download() {
    wanted=$1
    found=
    while IFS=' ' read -r checksum filename extra; do
        [ -n "$checksum" ] || continue
        # Canonical two-space sha256sum format only; no filenames are executed.
        if [ "$filename" = "$wanted" ]; then
            [ -z "$extra" ] && [ -z "$found" ] || die 'Malformed or duplicate checksum entry'
            case $checksum in *[!0-9a-f]*|'') die 'Invalid checksum';; esac
            [ "${#checksum}" -eq 64 ] || die 'Invalid checksum length'
            found=$checksum
        fi
    done < "$stage/SHA256SUMS"
    [ -n "$found" ] || die "Missing checksum: $wanted"
    fetch "$wanted" "$stage/$2"
    [ "$(digest "$stage/$2")" = "$found" ] || die "Checksum mismatch: $wanted"
}
verify_download "$asset" "$NAME"
verify_download "$asset.LICENSE" LICENSE
verify_download "$asset.THIRD_PARTY_NOTICES" THIRD_PARTY_NOTICES
chmod 755 "$stage/$NAME"
printf '%s\n' "$version" > "$stage/VERSION"
for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION; do printf '%s  %s\n' "$(digest "$stage/$f")" "$f"; done > "$stage/MANIFEST"
rm "$stage/SHA256SUMS"
# Remove only the verified oldest retained version; never arbitrary prefix files.
if [ -n "$previous" ]; then rm "$root/previous"; remove_generation "$previous"; fi
mv "$stage" "$root/v$version"
stage=$(mktemp -d "$root/.stage.XXXXXXXX")
if [ -n "$current" ]; then switch_pointer previous "$current"; fi
switch_pointer current "v$version"
if [ "$existing" = no ]; then
    for alias in "$NAME" "$LEGACY"; do ln -s "../share/$NAME/current/$NAME" "$prefix/bin/$alias"; done
fi
echo "Installed $NAME $version in $prefix/bin (legacy alias: $LEGACY)."
echo 'Unsigned SHA256SUMS verified integrity, not signer authenticity.'
echo "Add $prefix/bin to PATH yourself if needed; no shell files were changed."
