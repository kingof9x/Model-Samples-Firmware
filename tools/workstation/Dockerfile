# modded-samples dev container: the whole toolchain in one disposable image.
#   docker build -t modded-samples-dev -f tools/workstation/Dockerfile .
# Remove it all with tools/workstation/uninstall.sh
FROM ubuntu:24.04
COPY tools/workstation/install-toolchain.sh /tmp/install-toolchain.sh
RUN bash /tmp/install-toolchain.sh && rm /tmp/install-toolchain.sh && rm -rf /var/lib/apt/lists/*
ENV PATH="/opt/modded-samples/venv/bin:${PATH}"
LABEL org.opencontainers.image.title="modded-samples-dev"
WORKDIR /work
