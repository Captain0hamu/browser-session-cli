FROM alpine@sha256:469c9ea410b9215eaee7976ba6c0639039b444be8e5d638f7abbada189971eb2
RUN apk add --no-cache build-base cmake ninja pkgconf ca-certificates git \
    sqlite-dev lz4-dev jansson-dev curl-dev openssl-dev glib-dev \
    python3 py3-gobject3 py3-cryptography dbus bash zsh fish \
    coreutils util-linux findutils diffutils sed grep perl-utils
# Test-only: BusyBox ps lacks the numeric PID/PPID options used by TUI assertions.
RUN apk add --no-cache procps
RUN mkdir -p /work && chmod 1777 /work
ARG RUNNER_UID=1000
RUN grep -q "^[^:]*:[^:]*:${RUNNER_UID}:" /etc/passwd || \
    printf 'runner:x:%s:0:Synthetic gate:/work/home:/bin/sh\n' "$RUNNER_UID" >> /etc/passwd
ENV LANG=C.UTF-8 LC_ALL=C.UTF-8
WORKDIR /work
