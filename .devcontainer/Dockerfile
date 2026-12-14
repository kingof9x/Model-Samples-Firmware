# modded-samples dev container: every build tool for the Model:Samples mods, in one image.
#
# What is inside (versions pinned in versions.env, read by tools/workstation/setup):
#   - m68k-elf binutils 2.47 + gcc 16.2.0 (C only, with libgcc), built from source. This is the
#     compiler Modded Cycles' committed C mods (ACID, arp, ...) were built with, so `--check`
#     reproduces their bytes. C that calls the OS must use this m68k-elf ABI.
#   - binutils-m68k-linux-gnu + gcc-m68k-linux-gnu from apt (elekloader's default prefix, and
#     Modded Cycles' relocate_6ch.py --check needs m68k-linux-gnu-as).
#   - Python 3 venv at /opt/venv with unicorn + numpy (emulator proofs) and elekloader.
#   - Node 24 through nvm (web flasher builds and checks).
#   - git, gh, ripgrep, build-essential, make.
#   - Read-only reference checkouts in /opt/refs (elekloader, drumkilla's elektron-model-tweaks,
#     Modded Cycles), each at a pinned commit.
#
# No Elektron firmware is ever put in this image. The stock .syx lives in a folder on the host,
# mounted read-only at /firmware when the container runs.
#
# Build (tools/workstation/setup does this for you):
#   docker build -t modded-samples-dev -f .devcontainer/Dockerfile .devcontainer

# BASE_IMAGE can point at a mirror of ubuntu:24.04 when Docker Hub rate-limits you.
ARG BASE_IMAGE=ubuntu:24.04

# ---------------------------------------------------------------------------------------------
# Stage 1: build the bare-metal m68k-elf toolchain.
# ---------------------------------------------------------------------------------------------
FROM ${BASE_IMAGE} AS toolchain

ARG BINUTILS_VERSION=2.47
ARG BINUTILS_SHA256=154ab23b60070e8f27013c22977f1129425d67d1e8acd6e13010e617811e4cff
ARG GCC_VERSION=16.2.0
ARG GCC_SHA256=9296231e5ff5d044f417023a8c2027d766d74a42bc12bcffb4b1d890016e2011
# Ubuntu's archive serves the official GNU sources (the .orig tarballs; hashes from their .dsc).
ARG SRC_MIRROR=http://archive.ubuntu.com/ubuntu/pool/main
ARG PREFIX=/opt/m68k-elf

ENV DEBIAN_FRONTEND=noninteractive
# Optional extra CA certificate for a corporate or sandbox HTTPS proxy, passed as a build secret
# (never stored in the image): docker build --secret id=extra_ca,src=/path/ca.crt ...
RUN --mount=type=secret,id=extra_ca,required=false \
    apt-get update && apt-get install -y --no-install-recommends ca-certificates \
 && if [ -s /run/secrets/extra_ca ]; then cp /run/secrets/extra_ca /usr/local/share/ca-certificates/extra.crt && update-ca-certificates; fi \
 && apt-get install -y --no-install-recommends \
      build-essential curl xz-utils bzip2 texinfo bison flex \
      libgmp-dev libmpfr-dev libmpc-dev zlib1g-dev \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
RUN curl -fsSLo binutils.tar.xz "${SRC_MIRROR}/b/binutils/binutils_${BINUTILS_VERSION}.orig.tar.xz" \
 && echo "${BINUTILS_SHA256}  binutils.tar.xz" | sha256sum -c - \
 && tar xf binutils.tar.xz && rm binutils.tar.xz \
 && curl -fsSLo gcc-orig.tar.gz "${SRC_MIRROR}/g/gcc-16/gcc-16_${GCC_VERSION}.orig.tar.gz" \
 && echo "${GCC_SHA256}  gcc-orig.tar.gz" | sha256sum -c - \
 && tar xzf gcc-orig.tar.gz gcc-16-${GCC_VERSION}/gcc-${GCC_VERSION}.tar.xz && rm gcc-orig.tar.gz \
 && tar xf gcc-16-${GCC_VERSION}/gcc-${GCC_VERSION}.tar.xz && rm -r gcc-16-${GCC_VERSION}

# Same recipe as Modded Cycles notes/42 section 16 (the toolchain its committed bytes came from).
RUN mkdir build-binutils && cd build-binutils \
 && ../binutils-${BINUTILS_VERSION}/configure --target=m68k-elf --prefix=${PREFIX} \
      --disable-nls --disable-werror --disable-gdb --disable-gdbserver --disable-sim --disable-gprofng \
 && make -j"$(nproc)" && make install-strip \
 && cd .. && rm -rf build-binutils binutils-${BINUTILS_VERSION}

RUN mkdir build-gcc && cd build-gcc \
 && ../gcc-${GCC_VERSION}/configure --target=m68k-elf --prefix=${PREFIX} --disable-nls --without-isl \
      --without-headers --with-as=${PREFIX}/bin/m68k-elf-as --with-ld=${PREFIX}/bin/m68k-elf-ld \
      --enable-languages=c \
 && make -j"$(nproc)" all-gcc && make install-strip-gcc \
 && make -j"$(nproc)" all-target-libgcc && make install-target-libgcc \
 && cd .. && rm -rf build-gcc gcc-${GCC_VERSION}

# ---------------------------------------------------------------------------------------------
# Stage 2: the dev image.
# ---------------------------------------------------------------------------------------------
FROM ${BASE_IMAGE}

ARG NVM_VERSION=v0.42.0
ARG NODE_VERSION=24.24.0
ARG ELEKLOADER_COMMIT=5aa425f8336f2cdf37660d734afc421abb4f65ff
ARG MODEL_TWEAKS_COMMIT=98071694268dbc64f81debe6ba53551bb729519c
ARG MODDED_CYCLES_COMMIT=259441967e39b283e458e5027eda27c86a663562
ARG UNICORN_VERSION=2.1.4
ARG NUMPY_VERSION=2.3.5
ARG USERNAME=dev
ARG USER_UID=1000

ENV DEBIAN_FRONTEND=noninteractive \
    LANG=C.UTF-8

RUN --mount=type=secret,id=extra_ca,required=false \
    apt-get update && apt-get install -y --no-install-recommends ca-certificates \
 && if [ -s /run/secrets/extra_ca ]; then cp /run/secrets/extra_ca /usr/local/share/ca-certificates/extra.crt && update-ca-certificates; fi \
 && apt-get install -y --no-install-recommends \
      git gh ripgrep build-essential make curl xz-utils unzip less nano sudo \
      python3 python3-venv python3-pip python3-tk \
      binutils-m68k-linux-gnu gcc-m68k-linux-gnu \
      libgmp10 libmpfr6 libmpc3 zlib1g \
 && rm -rf /var/lib/apt/lists/*

COPY --from=toolchain /opt/m68k-elf /opt/m68k-elf

# A normal user (uid 1000, so files in the mounted repo stay yours on the host).
RUN if id ubuntu >/dev/null 2>&1; then userdel -r ubuntu; fi \
 && useradd -m -s /bin/bash -u ${USER_UID} ${USERNAME} \
 && echo "${USERNAME} ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/${USERNAME} && chmod 0440 /etc/sudoers.d/${USERNAME}

# Python: one venv for unicorn + numpy (emulator proofs) and elekloader (the linker, the SDK).
RUN python3 -m venv /opt/venv \
 && /opt/venv/bin/pip install --no-cache-dir --upgrade pip \
 && /opt/venv/bin/pip install --no-cache-dir "unicorn==${UNICORN_VERSION}" "numpy==${NUMPY_VERSION}"

# Read-only references, each at a pinned commit (refs/LOCK lists them).
RUN mkdir -p /opt/refs \
 && fetch() { git init -q "/opt/refs/$1" && git -C "/opt/refs/$1" remote add origin "$2" \
      && git -C "/opt/refs/$1" fetch -q --depth 1 origin "$3" && git -C "/opt/refs/$1" checkout -q FETCH_HEAD \
      && echo "$1 $2 $3" >> /opt/refs/LOCK; } \
 && fetch elekloader https://github.com/irpina/elekloader ${ELEKLOADER_COMMIT} \
 && fetch elektron-model-tweaks https://github.com/drumkilla/elektron-model-tweaks ${MODEL_TWEAKS_COMMIT} \
 && fetch Modded-Cycles https://github.com/18nelli18/Modded-Cycles ${MODDED_CYCLES_COMMIT} \
 && /opt/venv/bin/pip install --no-cache-dir -e /opt/refs/elekloader \
 && chown -R ${USERNAME}:${USERNAME} /opt/refs

# Node 24 through nvm (nvm checks Node's published SHA-256 sums when it installs).
ENV NVM_DIR=/opt/nvm
RUN git clone -q --depth 1 --branch ${NVM_VERSION} https://github.com/nvm-sh/nvm.git ${NVM_DIR} \
 && bash -c ". ${NVM_DIR}/nvm.sh && nvm install ${NODE_VERSION} && nvm alias default ${NODE_VERSION}" \
 && ln -s ${NVM_DIR}/versions/node/v${NODE_VERSION}/bin/node /usr/local/bin/node \
 && ln -s ${NVM_DIR}/versions/node/v${NODE_VERSION}/bin/npm /usr/local/bin/npm \
 && ln -s ${NVM_DIR}/versions/node/v${NODE_VERSION}/bin/npx /usr/local/bin/npx \
 && chown -R ${USERNAME}:${USERNAME} ${NVM_DIR}

ENV PATH=/opt/venv/bin:/opt/m68k-elf/bin:${PATH} \
    ELEKLOADER_CROSS=m68k-elf- \
    MODDED_SAMPLES_FIRMWARE=/firmware

COPY selftest.sh /usr/local/bin/modded-samples-selftest
COPY hello /opt/modded-samples/hello
RUN chmod 0755 /usr/local/bin/modded-samples-selftest \
 && echo '[ -s "$NVM_DIR/nvm.sh" ] && . "$NVM_DIR/nvm.sh"' >> /home/${USERNAME}/.bashrc \
 && printf '%s\n' \
      'echo "modded-samples dev container. Firmware folder (read-only): /firmware. Self-test: modded-samples-selftest"' \
      'echo "Never flash from here: you flash the device yourself, after reading the build notes."' \
      >> /home/${USERNAME}/.bashrc

USER ${USERNAME}
WORKDIR /workspaces/model-samples-mods
CMD ["bash", "-l"]
