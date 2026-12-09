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
    echo "Prerequisite: Linux kernel >= 5.3 (pidfd APIs); version checks do not prove sandbox/runtime compatibility."
    echo "A stable prefix lock and small uninstall receipts are retained under PREFIX/share."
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
    [ "${#1}" -le 64 ] || return 1
    case $1 in ''|*[!0-9.]*|.*|*.|*..*) return 1;; esac
    oldifs=$IFS; IFS=.; set -- $1; IFS=$oldifs
    [ "$#" -eq 3 ]
}
valid_version "$version" || die 'Version must be a fixed numeric X.Y.Z'
command -v uname >/dev/null 2>&1 || die 'Missing dependency: uname'
target=$(uname -s)-$(uname -m)
[ "$target" = Linux-x86_64 ] || die "Unsupported target: $target (supported: linux-x86_64)"
for cmd in uname id stat dirname mkdir rmdir mktemp mv cp chmod ln readlink rm cmp cat flock; do
    command -v "$cmd" >/dev/null 2>&1 || die "Missing dependency: $cmd"
done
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
locked=no
cleanup_stage() {
    if [ -n "$stage" ] && [ -d "$stage" ] && [ ! -L "$stage" ]; then
        if [ -d "$stage/journal" ] && [ ! -L "$stage/journal" ]; then
            rm -f "$stage/journal/RECORD" "$stage/journal/SHA256"
            rmdir "$stage/journal" 2>/dev/null || :
        fi
        for f in "$NAME" LICENSE THIRD_PARTY_NOTICES VERSION MANIFEST SHA256SUMS next; do rm -f "$stage/$f"; done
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
        case ${file##*/} in "$NAME"|LICENSE|THIRD_PARTY_NOTICES|VERSION|MANIFEST) ;; *) die "Foreign file in owned version: $file";; esac
        [ -f "$file" ] && [ ! -L "$file" ] || die 'Invalid owned file type'
        [ "$(stat -c %u "$file")" = "$uid" ] || die 'Foreign owned file'
        [ "$(stat -c %h "$file")" = 1 ] || die 'Hardlinked owned file refused'
        count=$((count + 1))
    done
    [ "$count" -eq 5 ] || die 'Incomplete owned version'
    [ "$(stat -c %s "$gen/MANIFEST")" -le 1024 ] && [ "$(stat -c %s "$gen/VERSION")" -le 65 ] || die 'Oversized ownership record'
    expected_version=${1#v}
    [ "$(cat "$gen/VERSION")" = "$expected_version" ] || die 'Modified version record'
    # Fixed ordered manifest: never source, eval, or execute manifest content.
    actual_manifest=$(make_manifest "$gen") || die 'Cannot hash owned files'
    [ "$actual_manifest" = "$(cat "$gen/MANIFEST")" ] || die 'Modified owned files; refusing operation'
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
    for which in current previous; do
        case $which in current) restore=$j_current;; previous) restore=$j_previous;; esac
        if [ "$restore" = - ]; then
            if [ -L "$root/$which" ]; then rm "$root/$which" || return 1; fi
        else switch_pointer "$which" "$restore" || return 1; fi
    done
    if [ "$j_operation" = install ]; then
        for alias in "$NAME" "$LEGACY"; do if [ -L "$prefix/bin/$alias" ]; then rm "$prefix/bin/$alias" || return 1; fi; done
    fi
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
                    case $leaf in "$NAME"|LICENSE|THIRD_PARTY_NOTICES|VERSION|MANIFEST) ;; *) die 'Foreign retired generation file';; esac;;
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
        for alias in "$NAME" "$LEGACY"; do
            path=$prefix/bin/$alias
            if [ -e "$path" ] || [ -L "$path" ]; then
                [ -L "$path" ] && [ "$(readlink "$path")" = "../share/$NAME/current/$NAME" ] || die 'Foreign executable during uninstall recovery'
            fi
        done
        for alias in "$NAME" "$LEGACY"; do if [ -L "$prefix/bin/$alias" ]; then rm "$prefix/bin/$alias" || return 1; fi; done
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
existing=no
if [ -e "$root" ]; then
    [ "$(stat -c %u "$root")" = "$uid" ] && [ "$(stat -c %a "$root")" = 700 ] || die 'Install state must be private and user-owned'
fi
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
    if [ "$mode" = uninstall ]; then echo "No owned $NAME installation remains; uninstall receipts retained."; exit 0; fi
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
        echo "Uninstalled owned $NAME files; runtime and browser data untouched."
        echo "Stable bootstrap lock and bounded uninstall receipts retained under $prefix/share."
        exit 0;;
    rollback)
        [ -n "$previous" ] || die 'No previous owned version available'
        newcurrent=$previous; newprevious=$current
        begin_transaction
        switch_pointer current "$previous"
        switch_pointer previous "$current"
        archive_journal
        echo "Rolled back to ${previous#v}"
        exit 0;;
esac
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
printf '%s\n' "$version" > "$stage/VERSION"
make_manifest "$stage" > "$stage/MANIFEST"
rm "$stage/SHA256SUMS"
if [ -e "$root/v$version" ]; then
    cmp -s "$stage/MANIFEST" "$root/v$version/MANIFEST" || die 'Retained version differs from release assets'
    cleanup_stage
else mv "$stage" "$root/v$version"; fi
stage=$(mktemp -d "$root/.stage.XXXXXXXX")
newcurrent=v$version; newprevious=$current
begin_transaction
if [ -n "$current" ]; then switch_pointer previous "$current"; fi
switch_pointer current "v$version"
if [ "$existing" = no ]; then
    for alias in "$NAME" "$LEGACY"; do ln -s "../share/$NAME/current/$NAME" "$prefix/bin/$alias"; done
fi
archive_journal
echo "Installed $NAME $version in $prefix/bin (legacy alias: $LEGACY)."
echo 'Unsigned SHA256SUMS verified integrity, not signer authenticity.'
echo "Add $prefix/bin to PATH yourself if needed; no shell files were changed."
