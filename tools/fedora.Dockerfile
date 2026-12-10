FROM fedora@sha256:f01112b9a1f1d0504ad962d9adfa401425033f8ab067e0a821904ebdde5b8ca5
RUN dnf install -y gcc cmake ninja-build pkgconf-pkg-config ca-certificates git \
    sqlite-devel lz4-devel jansson-devel libcurl-devel openssl-devel glib2-devel \
    python3 python3-gobject python3-cryptography dbus-daemon bash zsh fish \
    coreutils util-linux findutils diffutils sed perl-Digest-SHA
RUN mkdir -p /work && chmod 1777 /work
ARG RUNNER_UID=1000
RUN grep -q "^[^:]*:[^:]*:${RUNNER_UID}:" /etc/passwd || \
    printf 'runner:x:%s:0:Synthetic gate:/work/home:/bin/sh\n' "$RUNNER_UID" >> /etc/passwd
ENV LANG=C.UTF-8 LC_ALL=C.UTF-8
WORKDIR /work
