#!/usr/bin/env bash
# Build a static Emscripten GLib and GObject into ./sysroot.
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Upstream GLib is not an Emscripten target. This downloads the pinned
# release and applies Kleis Auke Wolthuizen's wasm-vips patch, then
# installs zlib, libffi, and glib. gwasm does not compile those
# libraries. Run this inside the wasm-glib image so emcc is on PATH.
# The sysroot is gitignored. Host glib2-devel is not usable here.

set -euo pipefail

VERSION_ZLIB="1.3.2"
VERSION_FFI="3.7.1"
VERSION_GLIB="2.89.3"

usage () {
	cat <<'EOF'
Build a static Emscripten GLib/GObject sysroot for examples/gobject.

build-sysroot.sh [--force]
build-sysroot.sh -h | --help
build-sysroot.sh --license

The install prefix is ./sysroot, next to this script. wasm-spec.yaml
points toolchain.pkg-config-path at sysroot/lib/pkgconfig.

--force rebuilds even when gobject-2.0.pc is already installed.

Requires, on PATH: emcc, emconfigure, node, meson, ninja, curl, patch,
pkg-config, tar, xz. The wasm-glib image has emcc and node. The others
are Fedora packages: meson ninja-build curl patch xz tar pkgconf-pkg-config.
gcc is used by libffi for a few build-machine tools (gcc).

Examples:
  podman run --rm --entrypoint bash -v "$PWD:$PWD:Z" -w "$PWD" \
    quay.io/zachpodbielniak/wasm-glib:0.1.0 -c \
    'dnf install -y meson ninja-build curl patch xz && ./build-sysroot.sh'
  ./build-sysroot.sh --force
EOF
}

license_text () {
	cat <<'EOF'
SPDX-License-Identifier: AGPL-3.0-or-later
Copyright (C) 2026 Zach Podbielniak
https://www.gnu.org/licenses/agpl-3.0.html
EOF
}

require_tools () {
	local missing
	local tool

	missing=0
	for tool in emcc emconfigure node meson ninja curl patch pkg-config tar xz gcc
	do
		if ! command -v "${tool}" >/dev/null 2>&1
		then
			echo "build-sysroot.sh: missing ${tool}" >&2
			missing=1
		fi
	done

	if [[ "${missing}" -ne 0 ]]
	then
		echo "Fedora packages: meson ninja-build curl patch xz tar pkgconf-pkg-config gcc" >&2
		echo "emcc, emconfigure, and node come from the wasm-glib image." >&2
		exit 1
	fi
}

fetch () {
	local url="${1}"
	local dest="${2}"

	curl -fsSL --retry 3 -o "${dest}" "${url}"
}

extract () {
	local archive="${1}"
	local dest="${2}"

	mkdir -p "${dest}"
	case "${archive}" in
		*.tar.xz)
			tar -xJf "${archive}" -C "${dest}" --strip-components=1
			;;
		*.tar.gz|*.tgz)
			tar -xzf "${archive}" -C "${dest}" --strip-components=1
			;;
		*)
			echo "build-sysroot.sh: unknown archive ${archive}" >&2
			exit 1
			;;
	esac
}

build_all () {
	local root="${1}"
	local sysroot="${2}"
	local deps="${3}"
	local cross
	local glib_minor

	cross="${root}/emscripten-cross.ini"
	glib_minor="${VERSION_GLIB%.*}"

	export CFLAGS="-O2"
	export CXXFLAGS="${CFLAGS}"
	export LDFLAGS="-L${sysroot}/lib -O2"
	export CPATH="${sysroot}/include"
	export PKG_CONFIG_PATH="${sysroot}/lib/pkgconfig"
	export EM_PKG_CONFIG_PATH="${PKG_CONFIG_PATH}"
	export PKG_CONFIG="pkg-config --static"
	export CHOST="wasm32-unknown-linux"
	MAKEFLAGS="-j$(nproc)"
	export MAKEFLAGS

	mkdir -p "${deps}" "${sysroot}"

	echo "build-sysroot.sh: zlib ${VERSION_ZLIB}"
	fetch \
		"https://github.com/madler/zlib/releases/download/v${VERSION_ZLIB}/zlib-${VERSION_ZLIB}.tar.xz" \
		"${deps}/zlib.tar.xz"
	extract "${deps}/zlib.tar.xz" "${deps}/zlib"
	(
		cd "${deps}/zlib"
		emconfigure ./configure --prefix="${sysroot}" --static --libdir="${sysroot}/lib"
		make install
	)

	echo "build-sysroot.sh: libffi ${VERSION_FFI}"
	fetch \
		"https://github.com/libffi/libffi/releases/download/v${VERSION_FFI}/libffi-${VERSION_FFI}.tar.gz" \
		"${deps}/libffi.tar.gz"
	extract "${deps}/libffi.tar.gz" "${deps}/ffi"
	(
		cd "${deps}/ffi"
		# emscripten rejects the exception tables this configure injects.
		sed -i 's/ -fexceptions//g' configure
		emconfigure ./configure \
			--host="${CHOST}" \
			--prefix="${sysroot}" \
			--libdir="${sysroot}/lib" \
			--enable-static \
			--disable-shared \
			--disable-dependency-tracking \
			--disable-builddir \
			--disable-multi-os-directory \
			--disable-raw-api \
			--disable-structs \
			--disable-docs
		make install
	)

	echo "build-sysroot.sh: glib ${VERSION_GLIB} (wasm-vips patch)"
	fetch \
		"https://download.gnome.org/sources/glib/${glib_minor}/glib-${VERSION_GLIB}.tar.xz" \
		"${deps}/glib.tar.xz"
	extract "${deps}/glib.tar.xz" "${deps}/glib"
	fetch \
		"https://github.com/GNOME/glib/compare/${VERSION_GLIB}...kleisauke:wasm-vips-${VERSION_GLIB}.patch" \
		"${deps}/glib-wasm.patch"
	(
		cd "${deps}/glib"
		patch -p1 --forward --input="${deps}/glib-wasm.patch"
		# Atomics and bulk memory are only enabled when emcc sees -pthread.
		CFLAGS="${CFLAGS} -pthread" meson setup _build \
			--prefix="${sysroot}" \
			--libdir="${sysroot}/lib" \
			--cross-file="${cross}" \
			--default-library=static \
			--buildtype=release \
			--force-fallback-for=pcre2,gvdb \
			-Dintrospection=disabled \
			-Dselinux=disabled \
			-Dxattr=false \
			-Dlibmount=disabled \
			-Dsysprof=disabled \
			-Dnls=disabled \
			-Dglib_debug=disabled \
			-Dtests=false \
			-Dglib_assert=false \
			-Dglib_checks=false
		meson install -C _build --tag devel
	)

	if [[ ! -f "${sysroot}/lib/pkgconfig/gobject-2.0.pc" ]]
	then
		echo "build-sysroot.sh: gobject-2.0.pc was not installed" >&2
		exit 1
	fi

	echo "build-sysroot.sh: installed ${sysroot}"
	PKG_CONFIG_ALLOW_CROSS=1 PKG_CONFIG_PATH="${sysroot}/lib/pkgconfig" \
		pkg-config --static --libs gobject-2.0 glib-2.0
}

main () {
	local root
	local sysroot
	local deps
	local force

	force=0
	root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
	sysroot="${root}/sysroot"
	deps="${root}/deps"

	while [[ $# -gt 0 ]]
	do
		case "${1}" in
			-h|--help)
				usage
				exit 0
				;;
			--license)
				license_text
				exit 0
				;;
			--force)
				force=1
				shift
				;;
			*)
				echo "build-sysroot.sh: unknown argument ${1}" >&2
				usage >&2
				exit 1
				;;
		esac
	done

	if [[ "${force}" -eq 0 && -f "${sysroot}/lib/pkgconfig/gobject-2.0.pc" ]]
	then
		echo "build-sysroot.sh: ${sysroot} already has gobject-2.0.pc (use --force to rebuild)"
		exit 0
	fi

	require_tools

	if [[ "${force}" -eq 1 ]]
	then
		rm -rf "${sysroot}" "${deps}"
	else
		rm -rf "${deps}"
	fi

	build_all "${root}" "${sysroot}" "${deps}"
}

main "$@"
