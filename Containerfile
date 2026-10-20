# Containerfile — wasm-glib development and WASI build image
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Image: quay.io/zachpodbielniak/wasm-glib:<version>
#
# The image carries gwasm, libwasm-glib, and the Fedora WASI toolchain
# (clang, lld, wasi-libc). It does not carry a WASI build of GLib.
# Projects whose wasm-spec.yaml lists glib packages need a sysroot
# where those packages were cross-built; mount it and set WASI_SYSROOT.

ARG BASE_IMAGE=registry.fedoraproject.org/fedora
ARG BASE_IMAGE_VERSION=44
FROM ${BASE_IMAGE}:${BASE_IMAGE_VERSION}

ARG VERSION=0.1.0

LABEL org.opencontainers.image.title="wasm-glib" \
      org.opencontainers.image.description="gwasm: build C projects into WebAssembly from wasm-spec.yaml" \
      org.opencontainers.image.version="${VERSION}" \
      org.opencontainers.image.source="https://quay.io/zachpodbielniak/wasm-glib" \
      org.opencontainers.image.licenses="AGPL-3.0-or-later" \
      org.opencontainers.image.vendor="Zach Podbielniak"

# gcc/make/glib build wasm-glib itself.
# clang/lld/wasi-libc build the modules gwasm drives.
# wasmedge runs a WASI command module so the image can smoke-test one.
RUN dnf install -y --setopt=install_weak_deps=False \
        gcc \
        make \
        pkgconf-pkg-config \
        git \
        glib2-devel \
        libyaml-devel \
        json-glib-devel \
        clang \
        lld \
        wasi-libc-devel \
        wasi-libc-static \
        wasmedge \
    && dnf clean all

WORKDIR /src
COPY . .

RUN make -j"$(nproc)" all \
    && make PREFIX=/usr install \
    && ldconfig

# Fedora lays the WASI sysroot at /usr/wasm32-wasi. The inner gwasm
# (what `gwasm --container` execs) uses this when the spec does not
# set toolchain.sysroot. Do not mount the host's /usr over this path.
ENV WASI_SYSROOT=/usr/wasm32-wasi

WORKDIR /work
ENTRYPOINT ["gwasm"]
CMD ["--help"]
