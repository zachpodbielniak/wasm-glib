# Containerfile — wasm-glib development and WASI build image
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Image: quay.io/zachpodbielniak/wasm-glib:<version>
#
# The image carries gwasm, libwasm-glib, the Fedora WASI toolchain
# (clang, lld, wasi-libc), and emcc from a pinned emsdk. It does not
# carry a WASI build of GLib. Projects whose wasm-spec.yaml lists glib
# packages need a sysroot where those packages were cross-built; mount
# it and set WASI_SYSROOT.

ARG BASE_IMAGE=registry.fedoraproject.org/fedora
ARG BASE_IMAGE_VERSION=44
FROM ${BASE_IMAGE}:${BASE_IMAGE_VERSION}

ARG VERSION=0.1.0
ARG EMSCRIPTEN_VERSION=6.0.13

LABEL org.opencontainers.image.title="wasm-glib" \
      org.opencontainers.image.description="gwasm: build C projects into WebAssembly from wasm-spec.yaml" \
      org.opencontainers.image.version="${VERSION}" \
      org.opencontainers.image.source="https://quay.io/zachpodbielniak/wasm-glib" \
      org.opencontainers.image.licenses="AGPL-3.0-or-later" \
      org.opencontainers.image.vendor="Zach Podbielniak"

# gcc/make/glib build wasm-glib itself.
# clang/lld/wasi-libc build the WASI modules gwasm drives.
# wasmedge runs a WASI command module so the image can smoke-test one.
# python3, xz, and bzip2 unpack the emsdk release. Fedora has no emcc package.
RUN dnf install -y --setopt=install_weak_deps=False \
        gcc \
        make \
        pkgconf-pkg-config \
        git \
        python3 \
        xz \
        bzip2 \
        glib2-devel \
        libyaml-devel \
        json-glib-devel \
        clang \
        lld \
        wasi-libc-devel \
        wasi-libc-static \
        wasmedge \
    && dnf clean all

# emsdk's own clang lives in upstream/bin. Leave it off PATH so `clang`
# stays Fedora's compiler and WASI builds keep /usr/wasm32-wasi.
# emcc finds its clang through /opt/emsdk/.emscripten.
# Do not symlink emcc out of that directory: the launcher opens emcc.py
# next to itself, and a /usr/local/bin link makes that lookup fail.
RUN git clone --depth 1 --branch "${EMSCRIPTEN_VERSION}" \
        https://github.com/emscripten-core/emsdk.git /opt/emsdk \
    && cd /opt/emsdk \
    && ./emsdk install "${EMSCRIPTEN_VERSION}" \
    && ./emsdk activate "${EMSCRIPTEN_VERSION}" \
    && test -f /opt/emsdk/.emscripten \
    && node_bin="$(find /opt/emsdk/node -type f -path '*/bin/node' -print -quit)" \
    && test -n "${node_bin}" \
    && ln -sfn "$(dirname "${node_bin}")" /opt/emsdk/node/current \
    && chmod -R a+rX /opt/emsdk \
    && rm -rf /opt/emsdk/.git /opt/emsdk/zips \
        /opt/emsdk/upstream/emscripten/tests \
    && printf '%s\n' 'int main(void){return 0;}' > /tmp/emcc-smoke.c \
    && EM_CONFIG=/opt/emsdk/.emscripten \
        /opt/emsdk/upstream/emscripten/emcc /tmp/emcc-smoke.c \
            -o /tmp/emcc-smoke.js -sENVIRONMENT=node \
    && /opt/emsdk/node/current/node /tmp/emcc-smoke.js \
    && chmod -R a+rwX /opt/emsdk/upstream/emscripten/cache \
    && rm -f /tmp/emcc-smoke.c /tmp/emcc-smoke.js /tmp/emcc-smoke.wasm

WORKDIR /src
COPY . .

# make treats an existing deps/yaml-glib/build archive as current.
# A host x86_64 archive links on amd64 and fails on aarch64.
# .containerignore drops that tree; refuse the build if it comes back.
RUN if test -e deps/yaml-glib/build; then \
        echo "refusing to link a copied deps/yaml-glib/build (arch-specific)" >&2; \
        exit 1; \
    fi \
    && make -j"$(nproc)" all \
    && make PREFIX=/usr install \
    && ldconfig

# Fedora lays the WASI sysroot at /usr/wasm32-wasi. The inner gwasm
# (what `gwasm --container` execs) uses this when the spec does not
# set toolchain.sysroot. Do not mount the host's /usr over this path.
ENV WASI_SYSROOT=/usr/wasm32-wasi \
    EMSDK=/opt/emsdk \
    EM_CONFIG=/opt/emsdk/.emscripten \
    PATH="/opt/emsdk/upstream/emscripten:/opt/emsdk/node/current:${PATH}"

WORKDIR /work
ENTRYPOINT ["gwasm"]
CMD ["--help"]
