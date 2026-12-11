#!/bin/sh
# Generated from install.sh.in and release.json; do not edit install.sh directly.
# Checksums detect corruption; unsigned same-origin checksums are not signatures.
set -eu
umask 077
NAME='seshpeek'
LEGACY='bsess'
TUI='seshui'
DEFAULT_VERSION='0.4.1'
REPOSITORY='Captain0hamu/seshpeek'
die() { echo "$NAME installer: $*" >&2; exit 1; }
usage() {
    echo "Usage: sh install.sh [--prefix PATH] [--version X.Y.Z] [--dry-run]"
    echo "                     [--update | --rollback | --uninstall] [--artifact-dir PATH]"
    echo "                     [--path auto|print|none] [--shell bash|zsh|fish]"
    echo "PATH defaults to auto; shell defaults to the basename of SHELL. No sudo or browser changes."
    echo "Prerequisite: Linux kernel >= 5.3 (pidfd APIs); version checks do not prove sandbox/runtime compatibility."
    echo "A stable prefix lock and small uninstall receipts are retained under PREFIX/share."
    echo "Bootstrap requires timeout; a TUI alias is installed only after a bounded verified-binary capability probe."
}
prefix=${HOME:?HOME must be set}/.local
version=$DEFAULT_VERSION
mode=install
dry=no
artifact_dir=
path_mode=auto
path_shell=
while [ "$#" -gt 0 ]; do
    case $1 in
        --prefix|--version|--artifact-dir|--path|--shell)
            option=$1; shift
            [ "$#" -gt 0 ] || die "Missing value for $option"
            case $option in --prefix) prefix=$1;; --version) version=$1;; --artifact-dir) artifact_dir=$1;; --path) path_mode=$1;; --shell) path_shell=$1;; esac;;
        --update|--rollback|--uninstall)
            [ "$mode" = install ] || die 'Choose only one lifecycle operation'
            mode=${1#--};;
        --dry-run) dry=yes;;
        --help|-h) usage; exit 0;;
        *) die "Unknown option: $1";;
    esac
    shift
done
case $path_mode in auto|print|none) ;; *) die 'PATH mode must be auto, print or none';; esac
case $path_shell in ''|bash|zsh|fish) ;; *) die 'Shell must be bash, zsh or fish';; esac
while [ "$prefix" != / ] && [ "${prefix%/}" != "$prefix" ]; do prefix=${prefix%/}; done
while [ -n "$artifact_dir" ] && [ "$artifact_dir" != / ] && [ "${artifact_dir%/}" != "$artifact_dir" ]; do artifact_dir=${artifact_dir%/}; done
valid_version() {
    [ "${#1}" -le 64 ] || return 1
    case $1 in ''|*[!0-9.]*|.*|*.|*..*) return 1;; esac
    oldifs=$IFS; IFS=.; set -- $1; IFS=$oldifs
    [ "$#" -eq 3 ]
}
valid_version "$version" || die 'Version must be a fixed numeric X.Y.Z'
command -v uname >/dev/null 2>&1 || die 'Missing dependency: uname'
target=$(uname -s)-$(uname -m)
[ "$target" = Linux-x86_64 ] || die "Unsupported target: $target (supported: linux-x86_64)"
for cmd in uname id stat dirname mkdir rmdir mktemp mv cp chmod ln readlink rm cmp cat flock grep dd timeout sh; do
    command -v "$cmd" >/dev/null 2>&1 || die "Missing dependency: $cmd"
done
grep_probe=$(printf 'seshpeek-probe\n' | LC_ALL=C grep -a -F -x -b -- seshpeek-probe) || die 'Missing required grep byte-offset capability (-a -F -x -b); install GNU grep before retrying'
[ "$grep_probe" = '0:seshpeek-probe' ] || die 'Unsupported grep byte-offset output; install GNU grep before retrying'
if command -v sha256sum >/dev/null 2>&1; then hash_tool=sha256sum
elif command -v shasum >/dev/null 2>&1; then hash_tool=shasum
else die 'Missing dependency: sha256sum or shasum'; fi
hash() {
    if [ "$hash_tool" = sha256sum ]; then sha256sum "$1"; else shasum -a 256 "$1"; fi
}
digest() { result=$(hash "$1") || die 'Hash command failed'; echo "${result%% *}"; }
make_manifest() {
    for manifest_file in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION; do
        checksum=$(digest "$1/$manifest_file") || return 1
        printf '%s  %s\n' "$checksum" "$manifest_file" || return 1
    done
    if [ -e "$1/FEATURES" ] || [ -L "$1/FEATURES" ]; then
        checksum=$(digest "$1/FEATURES") || return 1
        printf '%s  FEATURES\n' "$checksum" || return 1
    fi
}
kernel=$(uname -r) || die 'Cannot determine Linux kernel release'
[ "${#kernel}" -le 128 ] || die 'Unparseable Linux kernel release'
case $kernel in ''|*[!A-Za-z0-9._+-]*|.*) die 'Unparseable Linux kernel release';; esac
case $kernel in *.*) ;; *) die 'Unparseable Linux kernel release';; esac
kernel_major=${kernel%%.*}
kernel_rest=${kernel#*.}
kernel_minor=${kernel_rest%%[!0-9]*}
for number in "$kernel_major" "$kernel_minor"; do
    case $number in ''|*[!0-9]*) die 'Unparseable Linux kernel major/minor';; esac
    [ "${#number}" -le 4 ] || die 'Unparseable Linux kernel major/minor'
done
kernel_suffix=${kernel_rest#"$kernel_minor"}
case $kernel_suffix in ''|.[0-9]*|-?*|+?*) ;; *) die 'Unparseable Linux kernel release suffix';; esac
if [ "$kernel_major" -lt 5 ] || { [ "$kernel_major" -eq 5 ] && [ "$kernel_minor" -lt 3 ]; }; then
    die "Linux kernel >= 5.3 is required for pidfd APIs (found: $kernel)"
fi
# This is an API prerequisite, not evidence that Linux 5.3 was runtime-tested.
# Seccomp/sandbox policy may still deny required APIs on a newer kernel.
uid=$(id -u)
# Reject symlinks in every component, foreign owners and writable non-sticky ancestors.
# No privilege boundary against a malicious process running as this same user is claimed.
safe_path() {
    if printf '%s' "$1" | LC_ALL=C grep -q '[[:cntrl:]]'; then die 'Control characters in paths are not supported'; fi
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
retirement_draft=
path_tmp=
path_state_tmp=
locked=no
cleanup_stage() {
    if [ -n "$stage" ] && [ -d "$stage" ] && [ ! -L "$stage" ]; then
        if [ -d "$stage/journal" ] && [ ! -L "$stage/journal" ]; then
            rm -f "$stage/journal/RECORD" "$stage/journal/SHA256"
            rmdir "$stage/journal" 2>/dev/null || :
        fi
        for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION MANIFEST FEATURES PROBE SHA256SUMS next; do rm -f "$stage/$f"; done
        rmdir "$stage" 2>/dev/null || :
    fi
}
cleanup() {
    if [ "$locked" = yes ] && [ -d "$root/.transaction" ]; then
        # A failed recovery leaves the validated journal for the next invocation.
        # Run in a subshell so a persistent I/O error cannot recurse through traps.
        ( trap - 0 HUP INT TERM; set -e; recover_transaction ) || echo "$NAME installer: recovery pending; retry after fixing the I/O error" >&2
    fi
    cleanup_stage
    if [ -n "$path_tmp" ]; then rm -f "$path_tmp"; fi
    if [ -n "$path_state_tmp" ] && [ -d "$path_state_tmp" ] && [ ! -L "$path_state_tmp" ]; then
        for f in SNIPPET BLOCK RC1 RC2 MANIFEST; do rm -f "$path_state_tmp/$f"; done
        rmdir "$path_state_tmp" 2>/dev/null || :
    fi
    if [ -n "$retirement_draft" ] && [ -d "$retirement_draft" ] && [ ! -L "$retirement_draft" ]; then
        rm -f "$retirement_draft/RECORD" "$retirement_draft/SHA256"
        rmdir "$retirement_draft" 2>/dev/null || :
    fi
    if [ "$locked" = yes ]; then exec 9>&-; fi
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
    [ "$(stat -c %a "$gen")" = 700 ] || die 'Owned version directory must be private'
    count=0
    for file in "$gen"/* "$gen"/.[!.]* "$gen"/..?*; do
        [ -e "$file" ] || [ -L "$file" ] || continue
        case ${file##*/} in "$NAME"|LICENSE|THIRD_PARTY_NOTICES|VERSION|MANIFEST|FEATURES) ;; *) die "Foreign file in owned version: $file";; esac
        [ -f "$file" ] && [ ! -L "$file" ] || die 'Invalid owned file type'
        [ "$(stat -c %u "$file")" = "$uid" ] || die 'Foreign owned file'
        [ "$(stat -c %h "$file")" = 1 ] || die 'Hardlinked owned file refused'
        count=$((count + 1))
    done
    expected_count=5
    if [ -e "$gen/FEATURES" ] || [ -L "$gen/FEATURES" ]; then expected_count=6; generation_tui "$1" >/dev/null; fi
    [ "$count" -eq "$expected_count" ] || die 'Incomplete owned version'
    [ "$(stat -c %s "$gen/MANIFEST")" -le 1024 ] && [ "$(stat -c %s "$gen/VERSION")" -le 65 ] || die 'Oversized ownership record'
    expected_version=${1#v}
    [ "$(cat "$gen/VERSION")" = "$expected_version" ] || die 'Modified version record'
    # Fixed ordered manifest: never source, eval, or execute manifest content.
    actual_manifest=$(make_manifest "$gen") || die 'Cannot hash owned files'
    [ "$actual_manifest" = "$(cat "$gen/MANIFEST")" ] || die 'Modified owned files; refusing operation'
}
remove_generation() {
    for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION MANIFEST FEATURES; do rm -f "$root/$1/$f"; done
    rmdir "$root/$1"
}
verify_aliases() {
    for alias in "$NAME" "$LEGACY"; do
        path=$prefix/bin/$alias
        [ -L "$path" ] || die "Foreign or missing executable: $path"
        [ "$(readlink "$path")" = "../share/$NAME/current/$NAME" ] || die "Foreign executable symlink: $path"
    done
    if [ "$(generation_tui "$current")" = 1 ]; then verify_tui_alias; fi
}
generation_tui() {
    if [ -z "$1" ] || [ "$1" = - ]; then echo 0; return; fi
    capability=$root/$1/FEATURES
    if [ ! -e "$capability" ] && [ ! -L "$capability" ]; then echo 0; return; fi
    private_file "$capability" 6
    [ "$(stat -c %s "$capability")" = 6 ] || die 'Invalid generation FEATURES size'
    cap_value=$(cat "$capability")
    case $cap_value in tui=0|tui=1) ;; *) die 'Invalid generation FEATURES boolean';; esac
    [ "$(digest "$capability")" = "$(text_digest "$cap_value")" ] || die 'Invalid generation FEATURES encoding'
    if [ "$cap_value" = tui=1 ]; then [ -n "$TUI" ] || die 'TUI generation requires a configured TUI identity'; echo 1
    else echo 0; fi
}
verify_tui_alias() {
    [ -n "$TUI" ] && [ -L "$prefix/bin/$TUI" ] && [ "$(readlink "$prefix/bin/$TUI")" = "../share/$NAME/current/$NAME" ] && [ "$(stat -c %u "$prefix/bin/$TUI")" = "$uid" ] && [ "$(stat -c %h "$prefix/bin/$TUI")" = 1 ] || die 'Foreign or missing TUI executable'
}
check_tui_transition() {
    old_tui=$(generation_tui "$1") || return 1
    new_tui=$(generation_tui "$2") || return 1
    if [ "$old_tui" = 1 ]; then verify_tui_alias
    elif [ "$new_tui" = 1 ]; then
        [ ! -e "$prefix/bin/$TUI" ] && [ ! -L "$prefix/bin/$TUI" ] || die 'Refusing to overwrite foreign TUI executable'
    fi
}
remove_transition_tui() {
    if [ "$old_tui:$new_tui" = 1:0 ]; then verify_tui_alias; rm "$prefix/bin/$TUI" || return 1; fi
}
create_transition_tui() {
    if [ "$old_tui:$new_tui" = 0:1 ]; then ln -s "../share/$NAME/current/$NAME" "$prefix/bin/$TUI" || return 1; fi
}
private_file() {
    [ -f "$1" ] && [ ! -L "$1" ] || die 'Invalid transaction file type'
    [ "$(stat -c %u "$1")" = "$uid" ] && [ "$(stat -c %h "$1")" = 1 ] && [ "$(stat -c %a "$1")" = 600 ] || die 'Unsafe transaction file ownership, links or mode'
    [ "$(stat -c %s "$1")" -le "$2" ] || die 'Oversized transaction record'
}
valid_generation_name() { [ "$1" = - ] || { case $1 in v*) valid_version "${1#v}";; *) return 1;; esac; }; }
validate_journal() {
    journal=$1
    [ -d "$journal" ] && [ ! -L "$journal" ] && [ "$(stat -c %u "$journal")" = "$uid" ] && [ "$(stat -c %a "$journal")" = 700 ] || die 'Unsafe transaction directory'
    entries=0
    for item in "$journal"/* "$journal"/.[!.]* "$journal"/..?*; do
        [ -e "$item" ] || [ -L "$item" ] || continue
        case ${item##*/} in RECORD|SHA256) ;; *) die 'Foreign transaction entry';; esac
        entries=$((entries + 1))
    done
    [ "$entries" = 2 ] || die 'Incomplete transaction record'
    private_file "$journal/RECORD" 1024
    private_file "$journal/SHA256" 65
    [ "$(digest "$journal/RECORD")" = "$(cat "$journal/SHA256")" ] || die 'Transaction checksum mismatch'
    exec 8< "$journal/RECORD"
    IFS= read -r j_format <&8 && IFS= read -r j_operation <&8 &&
    IFS= read -r j_current <&8 && IFS= read -r j_previous <&8 &&
    IFS= read -r j_newcurrent <&8 && IFS= read -r j_newprevious <&8 &&
    IFS= read -r j_currenthash <&8 && IFS= read -r j_previoushash <&8 &&
    IFS= read -r j_newhash <&8 && IFS= read -r j_stage <&8 &&
    IFS= read -r j_end <&8 || die 'Truncated transaction record'
    if IFS= read -r extra <&8; then die 'Extra transaction fields'; fi
    exec 8<&-
    [ "$j_format" = "$NAME-transaction-1" ] && [ "$j_end" = end ] || die 'Invalid transaction format'
    for value in "$j_current" "$j_previous" "$j_newcurrent" "$j_newprevious"; do valid_generation_name "$value" || die 'Invalid transaction version'; done
    [ "$j_newcurrent" != - ] || die 'Missing transaction destination'
    case $j_stage in .stage.????????) case ${j_stage#.stage.} in *[!A-Za-z0-9]*) die 'Invalid transaction stage';; esac;; *) die 'Invalid transaction stage';; esac
    case $j_operation in
        install) [ "$j_current:$j_previous:$j_newprevious" = '-:-:-' ] || die 'Invalid install transaction';;
        update) [ "$j_current" != - ] && [ "$j_newprevious" = "$j_current" ] && [ "$j_newcurrent" != "$j_current" ] && [ "$j_newcurrent" != "$j_previous" ] || die 'Invalid update transaction';;
        rollback) [ "$j_current" != - ] && [ "$j_previous" != - ] && [ "$j_newcurrent:$j_newprevious" = "$j_previous:$j_current" ] || die 'Invalid rollback transaction';;
        *) die 'Unknown transaction operation';;
    esac
    [ "$j_current" = - ] || [ "$j_current" != "$j_previous" ] || die 'Duplicate transaction origins'
    for kind in current previous new; do
        case $kind in current) ref=$j_current; checksum=$j_currenthash;; previous) ref=$j_previous; checksum=$j_previoushash;; new) ref=$j_newcurrent; checksum=$j_newhash;; esac
        if [ "$ref" = - ]; then [ "$checksum" = - ] || die 'Unexpected transaction digest'
        else
            verify_generation "$ref"
            [ "$(digest "$root/$ref/MANIFEST")" = "$checksum" ] || die 'Transaction generation digest mismatch'
        fi
    done
}
check_recovery_paths() {
    for which in current previous; do
        if [ -e "$root/$which" ] || [ -L "$root/$which" ]; then
            value=$(pointer "$which")
            case $value in "$j_current"|"$j_previous"|"$j_newcurrent"|"$j_newprevious") ;; *) die 'Foreign transaction pointer';; esac
        fi
    done
    j_old_tui=$(generation_tui "$j_current") || return 1
    j_new_tui=$(generation_tui "$j_newcurrent") || return 1
    if [ "$j_old_tui" = 1 ] || [ "$j_new_tui" = 1 ]; then
        if [ -e "$prefix/bin/$TUI" ] || [ -L "$prefix/bin/$TUI" ]; then verify_tui_alias
        elif [ "$j_old_tui:$j_new_tui" = 1:1 ]; then die 'Missing retained TUI executable'; fi
    fi
    for alias in "$NAME" "$LEGACY"; do
        path=$prefix/bin/$alias
        if [ -e "$path" ] || [ -L "$path" ]; then
            [ -L "$path" ] && [ "$(readlink "$path")" = "../share/$NAME/current/$NAME" ] || die 'Foreign transaction executable'
        elif [ "$j_operation" != install ]; then die 'Missing transaction executable'; fi
    done
    abandoned=$root/$j_stage
    if [ "$abandoned" != "$stage" ] && { [ -e "$abandoned" ] || [ -L "$abandoned" ]; }; then
        [ -d "$abandoned" ] && [ ! -L "$abandoned" ] && [ "$(stat -c %u "$abandoned")" = "$uid" ] && [ "$(stat -c %a "$abandoned")" = 700 ] || die 'Unsafe abandoned transaction stage'
        for item in "$abandoned"/* "$abandoned"/.[!.]* "$abandoned"/..?*; do
            [ -e "$item" ] || [ -L "$item" ] || continue
            [ "${item##*/}" = next ] && [ -L "$item" ] || die 'Foreign abandoned stage contents'
            value=$(readlink "$item"); valid_generation_name "$value" || die 'Invalid abandoned pointer'
        done
    fi
}
switch_pointer() {
    if [ -L "$stage/next" ]; then
        value=$(readlink "$stage/next"); valid_generation_name "$value" && [ "$value" != - ] || die 'Invalid staged pointer'
        rm "$stage/next" || return 1
    fi
    ln -s "$2" "$stage/next" || return 1
    # GNU/Linux mv -T replaces the link itself, never follows a directory symlink.
    mv -Tf "$stage/next" "$root/$1"
}
archive_journal() {
    # Atomic journal retirement is the commit point. Retain verified generations
    # and small audit journals until uninstall: no destructive GC can break undo.
    destination=$root/.history.${stage##*.}
    [ ! -e "$destination" ] && [ ! -L "$destination" ] || die 'Transaction history collision'
    mv -T "$root/.transaction" "$destination"
}
recover_transaction() {
    validate_journal "$root/.transaction"
    check_recovery_paths
    if [ "$j_old_tui:$j_new_tui" = 0:1 ] && [ -L "$prefix/bin/$TUI" ]; then rm "$prefix/bin/$TUI" || return 1; fi
    for which in current previous; do
        case $which in current) restore=$j_current;; previous) restore=$j_previous;; esac
        if [ "$restore" = - ]; then
            if [ -L "$root/$which" ]; then rm "$root/$which" || return 1; fi
        else switch_pointer "$which" "$restore" || return 1; fi
    done
    if [ "$j_operation" = install ]; then
        for alias in "$NAME" "$LEGACY"; do if [ -L "$prefix/bin/$alias" ]; then rm "$prefix/bin/$alias" || return 1; fi; done
    fi
    if [ "$j_old_tui" = 1 ] && [ ! -L "$prefix/bin/$TUI" ]; then ln -s "../share/$NAME/current/$NAME" "$prefix/bin/$TUI" || return 1; fi
    abandoned=$root/$j_stage
    if [ "$abandoned" != "$stage" ] && { [ -e "$abandoned" ] || [ -L "$abandoned" ]; }; then
        if [ -L "$abandoned/next" ]; then rm "$abandoned/next" || return 1; fi
        rmdir "$abandoned" || return 1
    fi
    archive_journal || return 1
    echo "$NAME installer: restored prior installation after interrupted transaction" >&2
}
begin_transaction() {
    mkdir "$stage/journal"
    oldhash=-; prevhash=-
    if [ -n "$current" ]; then oldhash=$(digest "$root/$current/MANIFEST"); fi
    if [ -n "$previous" ]; then prevhash=$(digest "$root/$previous/MANIFEST"); fi
    printf '%s\n' "$NAME-transaction-1" "$mode" "${current:--}" "${previous:--}" "$newcurrent" "${newprevious:--}" "$oldhash" "$prevhash" "$(digest "$root/$newcurrent/MANIFEST")" "${stage##*/}" end > "$stage/journal/RECORD"
    digest "$stage/journal/RECORD" > "$stage/journal/SHA256"
    mv -T "$stage/journal" "$root/.transaction"
}
clean_abandoned_scratch() {
    scratch=$1
    for item in "$scratch"/* "$scratch"/.[!.]* "$scratch"/..?*; do
        [ -e "$item" ] || [ -L "$item" ] || continue
        [ "${item##*/}" = next ] && [ -L "$item" ] || return 1
        scratch_target=$(readlink "$item")
        valid_generation_name "$scratch_target" && [ "$scratch_target" != - ] || return 1
        verify_generation "$scratch_target"
    done
    if [ -L "$scratch/next" ]; then rm "$scratch/next" || return 1; fi
    rmdir "$scratch"
}
retirement_path() {
    # Only the already-supported, two-level owned layout can be retired.
    relative=$1
    case $relative in
        current|previous) retirement_type=link;;
        .lock) retirement_type=file;;
        */*)
            parent=${relative%/*}; leaf=${relative##*/}
            case $parent in
                v*) valid_generation_name "$parent" && [ "$parent" != - ] || die 'Invalid retired generation path'
                    case $leaf in "$NAME"|LICENSE|THIRD_PARTY_NOTICES|VERSION|MANIFEST|FEATURES) ;; *) die 'Foreign retired generation file';; esac;;
                .history.????????)
                    case ${parent#.history.} in *[!A-Za-z0-9]*) die 'Invalid retired history path';; esac
                    case $leaf in RECORD|SHA256) ;; *) die 'Foreign retired history file';; esac;;
                *) die 'Unsafe retirement path';;
            esac
            retirement_type=file;;
        v*) valid_generation_name "$relative" && [ "$relative" != - ] || die 'Invalid retired generation'; retirement_type=dir;;
        .history.????????)
            case ${relative#.history.} in *[!A-Za-z0-9]*) die 'Invalid retired history';; esac
            retirement_type=dir;;
        *) die 'Unsafe retirement path';;
    esac
}
validate_retirement() {
    retired_tui=0
    [ -d "$root" ] && [ ! -L "$root" ] && [ "$(stat -c %u "$root")" = "$uid" ] && [ "$(stat -c %a "$root")" = 700 ] || die 'Unsafe retired installation'
    receipt=$root/.retire
    [ -d "$receipt" ] && [ ! -L "$receipt" ] && [ "$(stat -c %u "$receipt")" = "$uid" ] && [ "$(stat -c %a "$receipt")" = 700 ] || die 'Unsafe uninstall receipt'
    receipt_count=0
    for item in "$receipt"/* "$receipt"/.[!.]* "$receipt"/..?*; do
        [ -e "$item" ] || [ -L "$item" ] || continue
        case ${item##*/} in RECORD|SHA256) ;; *) die 'Foreign uninstall receipt entry';; esac
        receipt_count=$((receipt_count + 1))
    done
    [ "$receipt_count" = 2 ] || die 'Incomplete uninstall receipt'
    private_file "$receipt/RECORD" 262144
    private_file "$receipt/SHA256" 65
    [ "$(digest "$receipt/RECORD")" = "$(cat "$receipt/SHA256")" ] || die 'Uninstall receipt checksum mismatch'
    actual_count=0
    for item in "$root"/* "$root"/.[!.]* "$root"/..?*; do
        [ -e "$item" ] || [ -L "$item" ] || continue
        [ "${item##*/}" != .retire ] || continue
        retirement_path "${item##*/}"
        actual_count=$((actual_count + 1))
        if [ "$retirement_type" = dir ]; then
            [ -d "$item" ] && [ ! -L "$item" ] && [ "$(stat -c %u "$item")" = "$uid" ] && [ "$(stat -c %a "$item")" = 700 ] || die 'Unsafe retired directory'
            for child in "$item"/* "$item"/.[!.]* "$item"/..?*; do
                [ -e "$child" ] || [ -L "$child" ] || continue
                retirement_path "${item##*/}/${child##*/}"
                actual_count=$((actual_count + 1))
            done
        fi
    done
    exec 8< "$receipt/RECORD"
    IFS= read -r header <&8 && [ "$header" = "$NAME-uninstall-1" ] || die 'Invalid uninstall receipt format'
    seen=:
    remaining_count=0
    record_count=0
    ended=no
    while IFS=' ' read -r type proof relative extra <&8; do
        if [ "$type" = end ]; then
            [ -z "$proof$relative$extra" ] || die 'Invalid uninstall receipt terminator'
            ended=yes; break
        fi
        record_count=$((record_count + 1))
        [ "$record_count" -le 4096 ] && [ -z "$extra" ] && [ -n "$relative" ] || die 'Invalid or oversized uninstall receipt'
        if [ "$type" = alias ]; then
            [ -n "$TUI" ] && [ "$relative" = "$TUI" ] && [ "$proof" = "../share/$NAME/current/$NAME" ] && [ "$retired_tui" = 0 ] || die 'Invalid or duplicate uninstall TUI alias record'
            retired_tui=1
            continue
        fi
        retirement_path "$relative"
        [ "$type" = "$retirement_type" ] || die 'Uninstall receipt type mismatch'
        case $seen in *":$relative:"*) die 'Duplicate uninstall receipt path';; esac
        seen=$seen$relative:
        case $type in
            file) case $proof in ''|*[!0-9a-f]*) die 'Invalid uninstall receipt digest';; esac
                [ "${#proof}" = 64 ] || die 'Invalid uninstall receipt digest length';;
            link) valid_generation_name "$proof" && [ "$proof" != - ] || die 'Invalid uninstall receipt link';;
            dir) [ "$proof" = - ] || die 'Invalid uninstall directory record';;
        esac
        path=$root/$relative
        if [ -e "$path" ] || [ -L "$path" ]; then
            remaining_count=$((remaining_count + 1))
            case $type in
                file)
                    [ -f "$path" ] && [ ! -L "$path" ] && [ "$(stat -c %u "$path")" = "$uid" ] && [ "$(stat -c %h "$path")" = 1 ] || die 'Unsafe retired file'
                    [ "$(digest "$path")" = "$proof" ] || die 'Modified retired file; refusing cleanup';;
                link) [ -L "$path" ] && [ "$(readlink "$path")" = "$proof" ] || die 'Modified retired link';;
                dir) [ -d "$path" ] && [ ! -L "$path" ] && [ "$(stat -c %u "$path")" = "$uid" ] && [ "$(stat -c %a "$path")" = 700 ] || die 'Unsafe retired directory';;
            esac
        fi
    done
    [ "$ended" = yes ] || die 'Truncated uninstall receipt'
    if IFS= read -r extra <&8; then die 'Extra uninstall receipt data'; fi
    exec 8<&-
    [ "$actual_count" = "$remaining_count" ] || die 'Unlisted retired files; refusing cleanup'
}
prepare_retirement() {
    # Drafts live outside the canonical root. A pre-publication SIGKILL may leave
    # an unverified private draft, but never blocks or authorizes root cleanup.
    retirement_draft=$(mktemp -d "$prefix/share/.$NAME-uninstall-draft.XXXXXXXX")
    {
        printf '%s\n' "$NAME-uninstall-1"
        if [ "$(generation_tui "$current")" = 1 ]; then printf 'alias ../share/%s/current/%s %s\n' "$NAME" "$NAME" "$TUI"; fi
        for which in current previous; do
            if [ -L "$root/$which" ]; then printf 'link %s %s\n' "$(readlink "$root/$which")" "$which"; fi
        done
        if [ -f "$root/.lock" ]; then printf 'file %s .lock\n' "$(digest "$root/.lock")"; fi
        for directory in "$root"/v* "$root"/.history.????????; do
            [ -d "$directory" ] || continue
            for file in "$directory"/*; do
                checksum=$(digest "$file") || return 1
                printf 'file %s %s/%s\n' "$checksum" "${directory##*/}" "${file##*/}"
            done
            printf 'dir - %s\n' "${directory##*/}"
        done
        printf 'end\n'
    } > "$retirement_draft/RECORD"
    private_file "$retirement_draft/RECORD" 262144
    lines=0
    while IFS= read -r line; do
        lines=$((lines + 1))
        [ "$lines" -le 4098 ] || die 'Too many owned entries for a bounded uninstall receipt'
    done < "$retirement_draft/RECORD"
    digest "$retirement_draft/RECORD" > "$retirement_draft/SHA256"
    mv -T "$retirement_draft" "$root/.retire"
    retirement_draft=
}
cut_over_retirement() {
    # .retire was atomically published before any aliases or owned files change.
    cleanup_stage
    stage=
    for stale in "$root"/.stage.????????; do
        [ -e "$stale" ] || [ -L "$stale" ] || continue
        [ -d "$stale" ] && [ ! -L "$stale" ] && [ "$(stat -c %u "$stale")" = "$uid" ] && [ "$(stat -c %a "$stale")" = 700 ] || die 'Unsafe uninstall scratch directory'
        clean_abandoned_scratch "$stale" || die 'Unverified uninstall scratch directory; preserved'
    done
    [ "$(stat -c %d "$root")" = "$(stat -c %d "$prefix/share")" ] || die 'Atomic uninstall requires the installation and share directory on the same filesystem'
    validate_retirement
    retired=$(mktemp -d "$prefix/share/.$NAME-retired.XXXXXXXX")
    mv -T "$root" "$retired"
    root=$retired
}
empty_retirement_reservation() {
    [ -d "$1" ] && [ ! -L "$1" ] && [ "$(stat -c %u "$1")" = "$uid" ] && [ "$(stat -c %a "$1")" = 700 ] || die 'Unsafe uninstall reservation'
    for item in "$1"/* "$1"/.[!.]* "$1"/..?*; do
        [ -e "$item" ] || [ -L "$item" ] || continue
        return 1
    done
    # A SIGKILL between mktemp and rename can leave an empty reservation. Keep
    # it rather than attributing an unrecorded directory to the installer.
    return 0
}
finish_retirement() {
    # Verify all remaining nodes before deleting any. Missing nodes are allowed
    # only when the bounded original receipt records their exact owned path.
    validate_retirement
    if [ ! -e "$canonical_root" ] && [ ! -L "$canonical_root" ]; then
        retire_aliases="$NAME $LEGACY"
        if [ "$retired_tui" = 1 ]; then
            retire_aliases="$retire_aliases $TUI"
            if [ -e "$prefix/bin/$TUI" ] || [ -L "$prefix/bin/$TUI" ]; then verify_tui_alias; fi
        fi
        for alias in $retire_aliases; do
            path=$prefix/bin/$alias
            if [ -e "$path" ] || [ -L "$path" ]; then
                [ -L "$path" ] && [ "$(readlink "$path")" = "../share/$NAME/current/$NAME" ] || die 'Foreign executable during uninstall recovery'
            fi
        done
        for alias in $retire_aliases; do if [ -L "$prefix/bin/$alias" ]; then rm "$prefix/bin/$alias" || return 1; fi; done
    fi
    while IFS=' ' read -r type proof relative extra; do
        case $type in file|link) rm -f "$root/$relative" || return 1;; esac
    done < "$root/.retire/RECORD"
    while IFS=' ' read -r type proof relative extra; do
        if [ "$type" = dir ] && [ -d "$root/$relative" ]; then rmdir "$root/$relative" || return 1; fi
    done < "$root/.retire/RECORD"
    # Retain the complete small receipt: deleting it in pieces would itself need
    # another recovery journal. It contains only public artifact hashes/paths.
}
shell_quote() {
    quote_rest=$1
    printf "'"
    while :; do
        case $quote_rest in
            *"'"*) printf '%s%s' "${quote_rest%%\'*}" "'\\''"; quote_rest=${quote_rest#*\'};;
            *) printf "%s'" "$quote_rest"; break;;
        esac
    done
}
text_digest() {
    if [ "$hash_tool" = sha256sum ]; then result=$(printf '%s\n' "$1" | sha256sum) || return 1
    else result=$(printf '%s\n' "$1" | shasum -a 256) || return 1; fi
    printf '%s\n' "${result%% *}"
}
stdin_digest() {
    if [ "$hash_tool" = sha256sum ]; then result=$(sha256sum) || return 1
    else result=$(shasum -a 256) || return 1; fi
    printf '%s\n' "${result%% *}"
}
path_setup() {
    p_backend=$1
    case $prefix in *:*) die 'A PATH directory cannot contain a colon; use --path none';; esac
    p_state=$prefix/share/.$NAME-path-$p_backend
    p_id=$(text_digest "$prefix") || die 'Cannot hash PATH ownership identity'
    p_begin="# >>> $NAME PATH $p_id >>>"
    p_end="# <<< $NAME PATH $p_id <<<"
    p_qbin=$(shell_quote "$prefix/bin")
    p_qsnippet=$(shell_quote "$p_state/SNIPPET")
    if [ "$p_backend" = fish ]; then
        p_snippet=$(printf '%s\n' "if not contains -- $p_qbin \$PATH" "    set -gx PATH $p_qbin \$PATH" end)
        p_source="if test -r $p_qsnippet; source $p_qsnippet; end"
    else
        p_snippet=$(printf '%s\n' 'case ":${PATH-}:" in' "    *:$p_qbin:*) ;;" "    *) PATH=$p_qbin\${PATH:+\":\$PATH\"} ;;" esac 'export PATH')
        p_source="if [ -r $p_qsnippet ]; then . $p_qsnippet; fi"
    fi
    p_block=$(printf '\n%s\n%s\n%s\n' "$p_begin" "$p_source" "$p_end")
}
path_manifest() {
    for p_manifest_field in SNIPPET BLOCK RC1 RC2; do
        case $p_manifest_field in SNIPPET) p_manifest_value=$p_snippet;; BLOCK) p_manifest_value=$p_block;; RC1) p_manifest_value=$p_rc1;; RC2) p_manifest_value=$p_rc2;; esac
        p_manifest_hash=$(text_digest "$p_manifest_value") || return 1
        printf '%s  %s\n' "$p_manifest_hash" "$p_manifest_field" || return 1
    done
}
path_state_validate() {
    [ -d "$p_state" ] && [ ! -L "$p_state" ] && [ "$(stat -c %u "$p_state")" = "$uid" ] && [ "$(stat -c %a "$p_state")" = 700 ] || die 'Unsafe managed PATH state'
    p_count=0
    for p_file in "$p_state"/* "$p_state"/.[!.]* "$p_state"/..?*; do
        [ -e "$p_file" ] || [ -L "$p_file" ] || continue
        case ${p_file##*/} in SNIPPET|BLOCK|RC1|RC2|MANIFEST) ;; *) die 'Foreign managed PATH state file';; esac
        private_file "$p_file" 8192
        p_count=$((p_count + 1))
    done
    for p_required in BLOCK RC1 RC2 MANIFEST; do private_file "$p_state/$p_required" 8192; done
    [ "$p_count" = 4 ] || [ "$p_count" = 5 ] || die 'Incomplete managed PATH state'
    p_rc1=$(cat "$p_state/RC1"); p_rc2=$(cat "$p_state/RC2")
    [ -n "$p_rc1" ] && [ -n "$p_rc2" ] && [ "$p_rc1" != "$p_rc2" ] || die 'Invalid managed PATH startup records'
    for p_field in BLOCK RC1 RC2; do
        case $p_field in BLOCK) p_value=$p_block;; RC1) p_value=$p_rc1;; RC2) p_value=$p_rc2;; esac
        p_actual_hash=$(digest "$p_state/$p_field") || die 'Cannot hash PATH metadata'
        p_expected_hash=$(text_digest "$p_value") || die 'Cannot hash expected PATH metadata'
        [ "$p_actual_hash" = "$p_expected_hash" ] || die 'Modified managed PATH metadata'
    done
    if [ -e "$p_state/SNIPPET" ] || [ -L "$p_state/SNIPPET" ]; then
        p_actual_hash=$(digest "$p_state/SNIPPET") || die 'Cannot hash PATH snippet'
        p_expected_hash=$(text_digest "$p_snippet") || die 'Cannot hash expected PATH snippet'
        [ "$p_actual_hash" = "$p_expected_hash" ] || die 'Modified managed PATH snippet'
    fi
    p_expected_manifest=$(path_manifest) || die 'Cannot hash PATH ownership manifest'
    [ "$(cat "$p_state/MANIFEST")" = "$p_expected_manifest" ] || die 'Modified managed PATH ownership manifest'
    p_owned=yes
}
safe_rc() {
    safe_path "$(dirname "$1")"
    if [ -e "$1" ] || [ -L "$1" ]; then
        [ -f "$1" ] && [ ! -L "$1" ] && [ "$(stat -c %u "$1")" = "$uid" ] && [ "$(stat -c %h "$1")" = 1 ] || die 'Unsafe shell startup file (symlink, owner, hardlink or type); use --path print or --path none'
        p_permissions=$(stat -c %a "$1")
        [ "$((0$p_permissions & 0022))" = 0 ] || die 'Writable untrusted shell startup file; use --path print'
        [ "$((0$p_permissions & 0200))" != 0 ] || die 'Read-only shell startup file; use --path print or --path none'
        [ "$((0$p_permissions & 07000))" = 0 ] || die 'Special-mode shell startup file; use --path print or --path none'
        [ "$(stat -c %s "$1")" -le 1048576 ] || die 'Shell startup file exceeds the 1 MiB safety limit'
    fi
}
rc_signature() {
    safe_rc "$1"
    if [ -e "$1" ]; then
        p_rc_stat=$(stat -c '%d:%i:%s:%a:%y:%z' "$1") || return 1
        p_rc_hash=$(digest "$1") || return 1
        printf '%s:%s\n' "$p_rc_stat" "$p_rc_hash"
    else printf 'absent\n'; fi
}
marker_offset() {
    if p_match=$(LC_ALL=C grep -a -F -x -b -- "$1" "$2"); then
        case $p_match in *'
'*) die 'Duplicate managed PATH markers';; esac
        printf '%s\n' "${p_match%%:*}"
    else
        p_status=$?
        [ "$p_status" = 1 ] || die 'Cannot inspect shell startup file'
        printf '%s\n' -
    fi
}
path_block_position() {
    safe_rc "$1"
    if [ ! -e "$1" ]; then printf '%s\n' -; return; fi
    p_first=$(marker_offset "$p_begin" "$1") || return 1
    p_last=$(marker_offset "$p_end" "$1") || return 1
    if [ "$p_first:$p_last" = '-:-' ]; then printf '%s\n' -; return; fi
    [ "$p_owned" = yes ] || die 'Foreign PATH block exists without installer ownership records'
    [ "$p_first" != - ] && [ "$p_last" != - ] && [ "$p_first" -gt 0 ] && [ "$p_last" -gt "$p_first" ] || die 'Modified managed PATH block; refusing startup changes'
    p_start=$((p_first - 1))
    p_length=$(stat -c %s "$p_state/BLOCK")
    dd if="$1" bs=65536 skip="$p_start" count="$p_length" iflag=skip_bytes,count_bytes status=none | cmp -s - "$p_state/BLOCK" || die 'Modified managed PATH block; refusing startup changes'
    printf '%s\n' "$p_start"
}
path_select_rc() {
    safe_path "$HOME"
    case $p_backend in
        bash)
            p_rc1=$HOME/.bashrc; p_rc2=$HOME/.profile
            for p_candidate in "$HOME/.bash_profile" "$HOME/.bash_login" "$HOME/.profile"; do
                if [ -e "$p_candidate" ] || [ -L "$p_candidate" ]; then p_rc2=$p_candidate; break; fi
            done;;
        zsh) p_rc1=${ZDOTDIR:-$HOME}/.zshrc; p_rc2=${ZDOTDIR:-$HOME}/.zprofile;;
        fish) p_rc1=${XDG_CONFIG_HOME:-$HOME/.config}/fish/config.fish; p_rc2=-;;
    esac
}
path_preflight() {
    p_backend=$path_shell
    if [ -z "$p_backend" ]; then p_backend=${SHELL-}; p_backend=${p_backend##*/}; fi
    if [ "$path_mode" != none ]; then case $prefix in *:*) die 'A PATH directory cannot contain a colon; use --path none';; esac; fi
    case $p_backend in bash|zsh|fish) ;; *) p_backend=;; esac
    [ "$path_mode" = auto ] && [ -n "$p_backend" ] || return 0
    path_setup "$p_backend"
    path_select_rc
    p_desired1=$p_rc1; p_desired2=$p_rc2
    p_owned=no
    if [ -e "$p_state" ] || [ -L "$p_state" ]; then
        path_state_validate
        [ "$p_rc1:$p_rc2" = "$p_desired1:$p_desired2" ] || die 'Shell startup selection changed since PATH setup; use --path print or --path none'
    fi
    p_sig1=$(rc_signature "$p_rc1") || return 1
    path_block_position "$p_rc1" >/dev/null
    p_sig2=-
    if [ "$p_rc2" != - ]; then p_sig2=$(rc_signature "$p_rc2") || return 1; path_block_position "$p_rc2" >/dev/null; fi
}
path_write_rc() {
    p_target=$1; p_action=$2; p_expected=$3
    [ "$(rc_signature "$p_target")" = "$p_expected" ] || die 'Shell startup file changed during installation; refusing overwrite'
    p_position=$(path_block_position "$p_target") || return 1
    if [ "$p_action:$p_position" = remove:- ] || { [ "$p_action" = append ] && [ "$p_position" != - ]; }; then return 0; fi
    mkdir -p "$(dirname "$p_target")"
    safe_path "$(dirname "$p_target")"
    path_tmp=$(mktemp "$(dirname "$p_target")/.$NAME-path.XXXXXXXX")
    if [ -e "$p_target" ]; then
        # Copy attributes before reconstructing data. Do not depend on a cp
        # implementation leaving existing destination bytes untouched.
        cp --attributes-only --preserve=mode,ownership,xattr -- "$p_target" "$path_tmp" || return 1
        p_original_size=$(stat -c %s "$p_target") || return 1
    else chmod 600 "$path_tmp" || return 1; p_original_size=0; fi
    p_length=$(stat -c %s "$p_state/BLOCK") || return 1
    if [ "$p_action" = append ]; then
        if [ -e "$p_target" ]; then cat "$p_target" > "$path_tmp" || return 1
        else : > "$path_tmp"; fi
        cat "$p_state/BLOCK" >> "$path_tmp" || return 1
        p_expected_size=$((p_original_size + p_length))
        p_content_hash=$({ if [ -e "$p_target" ]; then cat "$p_target" || exit 1; fi; cat "$p_state/BLOCK"; } | stdin_digest) || return 1
    else
        dd if="$p_target" bs=65536 count="$p_position" iflag=count_bytes conv=notrunc status=none > "$path_tmp" || return 1
        p_separator=no
        # If a user appended content after our block, do not merge that content
        # into an originally unterminated preceding line when removing the block.
        if [ "$p_position" -gt 0 ] && [ "$p_original_size" -gt "$((p_position + p_length))" ]; then
            p_lastbyte=$(dd if="$p_target" bs=65536 skip="$((p_position - 1))" count=1 iflag=skip_bytes,count_bytes status=none || exit 1; printf .) || return 1
            if [ "$p_lastbyte" != "$(printf '\n.')" ]; then p_separator=yes; printf '\n' >> "$path_tmp" || return 1; fi
        fi
        # uutils dd can truncate a redirected O_APPEND descriptor positioned at
        # zero when the suffix is empty. Explicit notrunc is required even when
        # no of= argument is present; do not rely on GNU dd's implicit behavior.
        dd if="$p_target" bs=65536 skip="$((p_position + p_length))" iflag=skip_bytes conv=notrunc status=none >> "$path_tmp" || return 1
        p_expected_size=$((p_original_size - p_length))
        if [ "$p_separator" = yes ]; then p_expected_size=$((p_expected_size + 1)); fi
        p_content_hash=$({
            dd if="$p_target" bs=65536 count="$p_position" iflag=count_bytes conv=notrunc status=none || exit 1
            if [ "$p_separator" = yes ]; then printf '\n' || exit 1; fi
            dd if="$p_target" bs=65536 skip="$((p_position + p_length))" iflag=skip_bytes conv=notrunc status=none
        } | stdin_digest) || return 1
    fi
    p_actual_size=$(stat -c %s "$path_tmp") || return 1
    p_actual_hash=$(digest "$path_tmp") || return 1
    [ "$p_actual_size:$p_actual_hash" = "$p_expected_size:$p_content_hash" ] || die 'Reconstructed shell startup content failed size/hash verification; original preserved'
    # Optimistic content/inode/mode check, under the prefix installer lock. No
    # privilege boundary against a malicious same-UID editor racing rename.
    [ "$(rc_signature "$p_target")" = "$p_expected" ] || die 'Shell startup file changed during installation; refusing overwrite'
    mv -T "$path_tmp" "$p_target" || return 1
    path_tmp=
}
path_instructions() {
    if [ -n "$p_backend" ]; then
        path_setup "$p_backend"
        if [ "$path_mode" = auto ]; then
            echo "PATH configured for $p_backend. Open a new terminal, or run in your current $p_backend shell:"
            if [ "$p_backend" = fish ]; then printf 'source %s\n' "$p_qsnippet"; else printf '. %s\n' "$p_qsnippet"; fi
        else
            echo "Manual $p_backend PATH command (no startup files changed):"
            printf '%s\n' "$p_snippet"
        fi
    else
        echo 'PATH not persisted: SHELL is unsupported or unset; choose --shell bash|zsh|fish.'
        echo "Run directly: $(shell_quote "$prefix/bin/$NAME")"
        echo 'For Bash/Zsh use the following command; for Fish use the separately labelled command:'
        path_setup bash; printf '%s\n' "$p_snippet"
        path_setup fish; printf 'Fish:\n%s\n' "$p_snippet"
    fi
    echo 'A child installer cannot change its parent shell environment.'
}
path_apply() {
    if [ "$path_mode" = none ]; then echo 'PATH setup disabled (--path none); no startup files changed.'; return; fi
    if [ "$path_mode" != auto ] || [ -z "$p_backend" ]; then path_instructions; return; fi
    if [ "$p_owned" = yes ]; then
        p_apply1=$p_rc1; p_apply2=$p_rc2
        path_state_validate
        [ "$p_rc1:$p_rc2" = "$p_apply1:$p_apply2" ] || die 'Managed PATH startup records changed during installation'
    fi
    [ "$(rc_signature "$p_rc1")" = "$p_sig1" ] || die 'Shell startup file changed during installation; use --update to retry PATH setup'
    if [ "$p_rc2" != - ]; then [ "$(rc_signature "$p_rc2")" = "$p_sig2" ] || die 'Shell startup file changed during installation; refusing overwrite'; fi
    if [ "$p_owned" = no ]; then
        path_state_tmp=$(mktemp -d "$prefix/share/.$NAME-path-stage.XXXXXXXX")
        printf '%s\n' "$p_snippet" > "$path_state_tmp/SNIPPET"
        printf '%s\n' "$p_block" > "$path_state_tmp/BLOCK"
        printf '%s\n' "$p_rc1" > "$path_state_tmp/RC1"
        printf '%s\n' "$p_rc2" > "$path_state_tmp/RC2"
        path_manifest > "$path_state_tmp/MANIFEST"
        [ ! -e "$p_state" ] && [ ! -L "$p_state" ] || die 'PATH ownership state appeared during installation'
        mv -T "$path_state_tmp" "$p_state"
        path_state_tmp=
        p_owned=yes
    elif [ ! -e "$p_state/SNIPPET" ]; then
        path_tmp=$(mktemp "$prefix/share/.$NAME-path-snippet.XXXXXXXX")
        printf '%s\n' "$p_snippet" > "$path_tmp"
        mv -T "$path_tmp" "$p_state/SNIPPET"
        path_tmp=
    fi
    path_write_rc "$p_rc1" append "$p_sig1"
    if [ "$p_rc2" != - ]; then path_write_rc "$p_rc2" append "$p_sig2"; fi
    path_instructions
}
path_remove_backend() {
    path_setup "$1"
    [ -e "$p_state" ] || [ -L "$p_state" ] || return 0
    path_state_validate
    p_sig1=$(rc_signature "$p_rc1") || return 1
    path_block_position "$p_rc1" >/dev/null || return 1
    p_sig2=-
    if [ "$p_rc2" != - ]; then p_sig2=$(rc_signature "$p_rc2") || return 1; path_block_position "$p_rc2" >/dev/null || return 1; fi
    path_write_rc "$p_rc1" remove "$p_sig1" || return 1
    if [ "$p_rc2" != - ]; then path_write_rc "$p_rc2" remove "$p_sig2" || return 1; fi
    path_state_validate
    if [ -f "$p_state/SNIPPET" ]; then rm "$p_state/SNIPPET" || return 1; fi
    echo "Removed owned $1 PATH blocks/snippet; small ownership records retained."
}
path_remove_all() {
    [ "$path_mode" = auto ] || { echo 'PATH startup cleanup skipped (--path print/none).'; return 0; }
    for p_cleanup_backend in bash zsh fish; do
        if ( trap - 0 HUP INT TERM; path_tmp=; trap 'if [ -n "$path_tmp" ]; then rm -f "$path_tmp"; fi' 0; path_remove_backend "$p_cleanup_backend" ); then :
        else echo "$NAME installer: PATH cleanup refused for $p_cleanup_backend; modified/unsafe user files and snippet were preserved" >&2; fi
    done
}
existing=no
if [ -e "$root" ]; then
    [ "$(stat -c %u "$root")" = "$uid" ] && [ "$(stat -c %a "$root")" = 700 ] || die 'Install state must be private and user-owned'
fi
case $mode in install|update) path_preflight;; esac
if [ "$dry" = yes ]; then
    if [ -e "$root/.retire" ] || [ -L "$root/.retire" ]; then
        validate_retirement
        echo 'Dry run: interrupted uninstall requires recovery; no state was changed.'
    fi
    if [ -e "$root/.transaction" ] || [ -L "$root/.transaction" ]; then
        validate_journal "$root/.transaction"; check_recovery_paths
        echo 'Dry run: interrupted transaction requires recovery; no state was changed.'
    fi
    echo "Dry run: $mode $NAME $version for linux-x86_64 in $prefix"
    echo "Fixed release URL: $url/$asset"
    echo 'Unsigned SHA256SUMS verifies integrity, not signer authenticity.'
    echo "Dry run PATH mode: $path_mode; no shell startup files changed."
    exit 0
fi
mkdir -p "$prefix/bin" "$prefix/share"
canonical_root=$root
stable_lock=$prefix/share/.$NAME-installer.lock
if [ -e "$stable_lock" ] || [ -L "$stable_lock" ]; then private_file "$stable_lock" 0; fi
# This inode is deliberately never unlinked, including during uninstall. Every
# canonical-root creation, cutover, recovery and EXIT cleanup uses the same lock.
exec 9>> "$stable_lock"
flock -n 9 || die 'Installation locked by another process'
locked=yes
for retired in "$prefix/share/.$NAME-retired."????????; do
    [ -e "$retired" ] || [ -L "$retired" ] || continue
    if empty_retirement_reservation "$retired"; then continue; fi
    root=$retired
    finish_retirement
done
root=$canonical_root
safe_path "$root"
if [ -e "$root/.retire" ] || [ -L "$root/.retire" ]; then
    cut_over_retirement
    finish_retirement
    root=$canonical_root
fi
if [ ! -e "$root" ]; then
    if [ "$mode" = uninstall ]; then path_remove_all; echo "No owned $NAME installation remains; uninstall receipts retained."; exit 0; fi
    [ "$mode" = install ] || die 'No owned installation found'
    mkdir "$root"
fi
[ "$(stat -c %u "$root")" = "$uid" ] && [ "$(stat -c %a "$root")" = 700 ] || die 'Install state must be private and user-owned'
stage=$(mktemp -d "$root/.stage.XXXXXXXX")
if [ -e "$root/.transaction" ] || [ -L "$root/.transaction" ]; then
    recover_transaction
    cleanup_stage
    stage=$(mktemp -d "$root/.stage.XXXXXXXX")
fi
current=
previous=
if [ -e "$root/current" ] || [ -L "$root/current" ]; then
    existing=yes
    current=$(pointer current)
    verify_generation "$current"
    if [ -e "$root/previous" ] || [ -L "$root/previous" ]; then previous=$(pointer previous); verify_generation "$previous"; fi
    [ "$current" != "$previous" ] || die 'Duplicate version pointers'
fi
for entry in "$root"/* "$root"/.[!.]* "$root"/..?*; do
    [ -e "$entry" ] || [ -L "$entry" ] || continue
    case ${entry##*/} in
        current|previous|"${stage##*/}") ;;
        .lock) private_file "$entry" 0;;
        v*) valid_generation_name "${entry##*/}" || die 'Foreign generation name'; verify_generation "${entry##*/}";;
        .history.????????) validate_journal "$entry";;
        .stage.????????)
            # A pre-journal SIGKILL may leave incomplete downloads. Never delete
            # unverified abandoned material; an empty scratch directory is safe.
            [ -d "$entry" ] && [ ! -L "$entry" ] && [ "$(stat -c %u "$entry")" = "$uid" ] && [ "$(stat -c %a "$entry")" = 700 ] || die 'Unsafe abandoned stage'
            if ! clean_abandoned_scratch "$entry"; then
                [ "$mode" != uninstall ] || die 'Unverified abandoned stage; inspect it before uninstalling'
                echo "$NAME installer: preserved unverified abandoned stage: $entry" >&2
            fi;;
        *) die "Foreign installation entry: $entry";;
    esac
done
if [ "$existing" = yes ]; then
    [ "$mode" != install ] || die 'Already installed; use --update explicitly'
    verify_aliases
else
    [ "$mode" = install ] || die 'No owned installation found'
    [ ! -e "$root/previous" ] && [ ! -L "$root/previous" ] || die 'Unexpected previous pointer'
    for alias in "$NAME" "$LEGACY"; do [ ! -e "$prefix/bin/$alias" ] && [ ! -L "$prefix/bin/$alias" ] || die 'Refusing to overwrite foreign executable'; done
fi
case $mode in
    uninstall)
        verify_aliases
        prepare_retirement
        cut_over_retirement
        finish_retirement
        path_remove_all
        echo "Uninstalled owned $NAME files; runtime and browser data untouched."
        echo "Stable bootstrap lock and bounded uninstall receipts retained under $prefix/share."
        exit 0;;
    rollback)
        [ -n "$previous" ] || die 'No previous owned version available'
        newcurrent=$previous; newprevious=$current
        check_tui_transition "$current" "$newcurrent"
        begin_transaction
        remove_transition_tui
        switch_pointer current "$previous"
        switch_pointer previous "$current"
        create_transition_tui
        archive_journal
        echo "Rolled back to ${previous#v}"
        exit 0;;
esac
if [ "v$version" = "$current" ] && [ "$mode" = update ]; then
    path_apply
    echo "$NAME $version is already installed; PATH setup checked."
    exit 0
fi
[ "v$version" != "$current" ] && [ "v$version" != "$previous" ] || die 'Version already retained; use --rollback or choose a new version'
if [ -z "$artifact_dir" ]; then command -v curl >/dev/null 2>&1 || die 'Missing dependency: curl'; fi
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
feature_tui=0
if [ -n "$TUI" ]; then
    # The approved root completion query performs no browser/profile/network IO.
    # Bound runtime and regular-file output; never execute a manifest or eval.
    probe_status=0
    timeout --signal=KILL 3 sh -c 'ulimit -f 8 || exit 125; exec "$@"' "$NAME-probe" "$stage/$NAME" __complete tui > "$stage/PROBE" 2>/dev/null || probe_status=$?
    [ "$probe_status" -lt 124 ] || die 'Bounded TUI capability probe failed or timed out; prior installation preserved'
    [ "$(stat -c %s "$stage/PROBE")" -le 4096 ] || die 'TUI capability probe exceeded output limit'
    if [ "$probe_status" = 0 ] && [ "$(digest "$stage/PROBE")" = "$(text_digest tui)" ]; then feature_tui=1; fi
    rm "$stage/PROBE"
fi
printf 'tui=%s\n' "$feature_tui" > "$stage/FEATURES"
printf '%s\n' "$version" > "$stage/VERSION"
make_manifest "$stage" > "$stage/MANIFEST"
rm "$stage/SHA256SUMS"
if [ -e "$root/v$version" ]; then
    if [ ! -e "$root/v$version/FEATURES" ] && [ "$feature_tui" = 0 ]; then
        # Reuse a fully verified pre-FEATURES generation without rewriting its
        # original manifest (historical journals retain that manifest's hash).
        for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION; do cmp -s "$stage/$f" "$root/v$version/$f" || die 'Retained version differs from release assets'; done
    else cmp -s "$stage/MANIFEST" "$root/v$version/MANIFEST" || die 'Retained version differs from release assets'; fi
    cleanup_stage
else mv "$stage" "$root/v$version"; fi
stage=$(mktemp -d "$root/.stage.XXXXXXXX")
newcurrent=v$version; newprevious=$current
check_tui_transition "$current" "$newcurrent"
begin_transaction
remove_transition_tui
if [ -n "$current" ]; then switch_pointer previous "$current"; fi
switch_pointer current "v$version"
if [ "$existing" = no ]; then
    for alias in "$NAME" "$LEGACY"; do ln -s "../share/$NAME/current/$NAME" "$prefix/bin/$alias"; done
fi
create_transition_tui
archive_journal
echo "Installed $NAME $version in $prefix/bin (legacy alias: $LEGACY)."
if [ "$new_tui" = 1 ]; then echo "Dedicated TUI entrypoint: $prefix/bin/$TUI"; fi
echo 'Unsigned SHA256SUMS verified integrity, not signer authenticity.'
path_apply
