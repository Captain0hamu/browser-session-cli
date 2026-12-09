FROM debian@sha256:8aa5a7bf5a1955bddbe7d74fcdd0b91ab30e74362a8b73af672b0481b35b44a0

ENV DEBIAN_FRONTEND=noninteractive
COPY google-chrome.deb /tmp/google-chrome.deb
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config ca-certificates git \
    libsqlite3-dev liblz4-dev libjansson-dev libcurl4-openssl-dev \
    libssl-dev libglib2.0-dev python3 python3-gi python3-cryptography \
    gir1.2-glib-2.0 dbus dbus-x11 gnome-keyring bash zsh fish firefox-esr \
    /tmp/google-chrome.deb \
    && rm /tmp/google-chrome.deb
COPY geckodriver.tar.gz /tmp/geckodriver.tar.gz
RUN tar -xzf /tmp/geckodriver.tar.gz -C /usr/local/bin geckodriver \
    && rm /tmp/geckodriver.tar.gz \
    && useradd --create-home --uid 1000 runner \
    && mkdir /work && chown runner:runner /work
COPY test-debian.sh /usr/local/bin/test-debian
RUN chmod 0644 /usr/local/bin/test-debian
ENV BSESS_FIREFOX_BINARY=/usr/bin/firefox-esr \
    BSESS_GECKODRIVER_BINARY=/usr/local/bin/geckodriver \
    BSESS_CHROME_BINARY=/usr/bin/google-chrome-stable \
    LANG=C.UTF-8 LC_ALL=C.UTF-8
USER runner
WORKDIR /work
CMD ["sh", "/usr/local/bin/test-debian", "--inside"]
