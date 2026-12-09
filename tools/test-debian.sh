#!/bin/sh
# Disposable native Debian gate. Download hashes are pins, not signature claims.
set -eu
umask 077

if [ "${1:-}" = --inside ]; then
    mkdir -p /work/source /work/tmp
    chmod 700 /work/tmp
    export TMPDIR=/work/tmp
    cp -a /src/CMakeLists.txt /src/release.json /src/LICENSE /src/flake.nix /src/flake.lock \
        /src/install.sh /src/install.sh.in /src/src /src/include /src/data /src/tests \
        /src/cmake /src/tools /src/.github /work/source/
    (cd /work/source && find . -type f -print0 | sort -z | xargs -0 sha256sum) > /logs/source-sha256.txt
    dpkg-query -W -f='${binary:Package}=${Version}\n' > /logs/packages.txt
    {
        uname -sm
        cc --version
        cmake --version
        firefox-esr --version
        geckodriver --version
        google-chrome-stable --version
    } > /logs/versions.txt 2>&1
    cat > /work/curl-probe.c <<'EOF'
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    const curl_version_info_data *v = curl_version_info(CURLVERSION_NOW);
    int ws = 0, wss = 0;
    for (const char *const *p = v->protocols; *p; p++) {
        if (!strcmp(*p, "ws")) ws = 1;
        if (!strcmp(*p, "wss")) wss = 1;
    }
    printf("libcurl=%s ws=%d wss=%d\n", v->version, ws, wss);
    return !(ws && wss);
}
EOF
    cc /work/curl-probe.c $(pkg-config --cflags --libs libcurl) -o /work/curl-probe
    /work/curl-probe > /logs/curl.txt
    cat /logs/curl.txt
    failed=0
    run_logged() {
        label=$1
        shift
        if "$@" > "/logs/$label.log" 2>&1; then
            echo "$label PASS" | tee -a /logs/status.txt
        else
            status=$?
            echo "$label FAIL exit=$status" | tee -a /logs/status.txt
            tail -n 50 "/logs/$label.log"
            failed=1
            return 1
        fi
    }
    for mode in release asan; do
        sanitize=OFF
        build_type=Release
        if [ "$mode" = asan ]; then sanitize=ON; build_type=Debug; fi
        build=/work/build-$mode
        if run_logged "$mode-configure" cmake -S /work/source -B "$build" -G Ninja \
            -DCMAKE_BUILD_TYPE="$build_type" -DBSESS_SANITIZE="$sanitize" \
            && run_logged "$mode-build" cmake --build "$build" -j4; then
            {
                readelf -l "$build/seshpeek"
                readelf -d "$build/seshpeek"
                ldd "$build/seshpeek"
            } > "/logs/$mode-elf.txt" 2>&1
            run_logged "$mode-ctest" ctest --test-dir "$build" --verbose --output-on-failure || :
            run_logged "$mode-firefox" python3 /work/source/tests/smoke_live.py "$build/seshpeek" --browser firefox || :
            run_logged "$mode-chrome" python3 /work/source/tests/smoke_live.py "$build/seshpeek" --browser chrome || :
            run_logged "$mode-keyring" python3 /work/source/tests/smoke_chrome_offline.py "$build/seshpeek" || :
        fi
    done
    exit "$failed"
fi

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/bsess-debian.XXXXXX")
mkdir "$work/context" "$work/logs"
# The fixed UID 1000 container runner needs this bind mount writable across host
# UIDs. The enclosing host mktemp directory stays 0700 and blocks other users.
# All contents are synthetic diagnostics, never browser accounts or secrets.
chmod 777 "$work/logs"
echo "Gate logs: $work/logs"
curl -fsSL --retry 2 \
    https://github.com/mozilla/geckodriver/releases/download/v0.37.1/geckodriver-v0.37.1-linux64.tar.gz \
    -o "$work/context/geckodriver.tar.gz"
# Matches the official GitHub release asset API digest (not a verified signature).
echo "e815130ea95983e162ae91843b48d3a3ce991735635fce83a647afde21e09f7e  $work/context/geckodriver.tar.gz" | sha256sum -c -
curl -fsSL --retry 2 \
    https://dl.google.com/linux/chrome/deb/pool/main/g/google-chrome-stable/google-chrome-stable_158.0.8127.88-1_amd64.deb \
    -o "$work/context/google-chrome.deb"
# Equivalent to the project's Nix-pinned sha256-play2wCoy38ToddU9qrZH4QBSQZFLG37fz6tkwNdoDs=.
echo "a656b2db00a8cb7f13a1d754f6aad91f84014906452c6dfb7f3ead93035da03b  $work/context/google-chrome.deb" | sha256sum -c -
cp "$repo/tools/debian.Dockerfile" "$work/context/Dockerfile"
cp "$repo/tools/test-debian.sh" "$work/context/test-debian.sh"
image="bsess-debian-gate:$(basename "$work")"
if ! docker build --platform linux/amd64 -t "$image" "$work/context" > "$work/logs/image-build.log" 2>&1; then
    tail -n 60 "$work/logs/image-build.log"
    exit 1
fi
docker image inspect "$image" > "$work/logs/image.json"
# Non-root browser sandbox needs user namespaces; default Docker seccomp blocked
# unshare -Ur in this environment. This changes only this disposable container.
docker run --rm --platform linux/amd64 --shm-size=1g \
    --security-opt seccomp=unconfined \
    --mount "type=bind,src=$repo,dst=/src,readonly" \
    --mount "type=bind,src=$work/logs,dst=/logs" \
    "$image"
