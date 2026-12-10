FROM ubuntu@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config ca-certificates git \
    libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev libssl-dev libglib2.0-dev \
    python3 python3-gi python3-cryptography gir1.2-glib-2.0 dbus bash zsh fish \
    coreutils util-linux findutils diffutils sed libdigest-sha-perl
RUN mkdir -p /work && chmod 1777 /work
ARG RUNNER_UID=1000
RUN grep -q "^[^:]*:[^:]*:${RUNNER_UID}:" /etc/passwd || \
    printf 'runner:x:%s:0:Synthetic gate:/work/home:/bin/sh\n' "$RUNNER_UID" >> /etc/passwd
ENV LANG=C.UTF-8 LC_ALL=C.UTF-8
WORKDIR /work
