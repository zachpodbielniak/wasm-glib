# config.mk - wasm-glib configuration
# Host-side driver that builds C projects into WebAssembly modules.
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Override any variable on the command line:
#   make DEBUG=1
#   make PREFIX=/usr/local

# ── Project info ──────────────────────────────────────────────────────
PROJECT_NAME := wasm-glib
VERSION_MAJOR := 0
VERSION_MINOR := 1
VERSION_MICRO := 1
VERSION := $(VERSION_MAJOR).$(VERSION_MINOR).$(VERSION_MICRO)
API_VERSION := 1.0
SO_VERSION := $(VERSION_MAJOR)

BIN_NAME := gwasm

# ── Installation directories ─────────────────────────────────────────
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin

# Fedora/RHEL use lib64. Debian always uses lib. Override with LIBDIR=.
LIBDIR_SUFFIX := $(shell \
	if [ -f /etc/debian_version ]; then echo lib; \
	elif [ -d /usr/lib64 ]; then echo lib64; \
	else echo lib; fi)
LIBDIR ?= $(PREFIX)/$(LIBDIR_SUFFIX)

INCLUDEDIR ?= $(PREFIX)/include
DATADIR ?= $(PREFIX)/share
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig
GIRDIR ?= $(DATADIR)/gir-1.0
TYPELIBDIR ?= $(LIBDIR)/girepository-1.0

# ── Build directories ────────────────────────────────────────────────
BUILDDIR := build
OBJDIR_DEBUG := $(BUILDDIR)/debug/obj
OBJDIR_RELEASE := $(BUILDDIR)/release/obj
BINDIR_DEBUG := $(BUILDDIR)/debug
BINDIR_RELEASE := $(BUILDDIR)/release

# ── Build options (0 or 1) ───────────────────────────────────────────
DEBUG ?= 0
ASAN ?= 0
UBSAN ?= 0
BUILD_GIR ?= 0
BUILD_TESTS ?= 1

ifeq ($(DEBUG),1)
    OBJDIR := $(OBJDIR_DEBUG)
    OUTDIR := $(BINDIR_DEBUG)
    BUILD_TYPE := debug
else
    OBJDIR := $(OBJDIR_RELEASE)
    OUTDIR := $(BINDIR_RELEASE)
    BUILD_TYPE := release
endif

# ── Compiler and tools ───────────────────────────────────────────────
CC := gcc
AR := ar
PKG_CONFIG ?= pkg-config
GIR_SCANNER ?= g-ir-scanner
GIR_COMPILER ?= g-ir-compiler
INSTALL := install
INSTALL_PROGRAM := $(INSTALL) -m 755
INSTALL_DATA := $(INSTALL) -m 644
MKDIR_P := mkdir -p

# ── C standard and warnings ─────────────────────────────────────────
# No -Wno-* flags. Unused parameters get an explicit (void) cast.
CSTD := -std=gnu89
WARNINGS := -Wall -Wextra -Wformat=2 -Wshadow -Werror

# ── Base compiler flags ──────────────────────────────────────────────
CFLAGS_BASE := $(CSTD) $(WARNINGS)
CFLAGS_BASE += -fPIC
CFLAGS_BASE += -DWASM_GLIB_COMPILATION
CFLAGS_BASE += -DWASM_GLIB_VERSION=\"$(VERSION)\"
CFLAGS_BASE += -DG_LOG_DOMAIN=\"WasmGlib\"

ifeq ($(DEBUG),1)
    CFLAGS_BUILD := -g -O0 -DDEBUG
else
    CFLAGS_BUILD := -O2 -DNDEBUG
endif

ifeq ($(ASAN),1)
    CFLAGS_BUILD += -fsanitize=address -fno-omit-frame-pointer
    LDFLAGS_ASAN := -fsanitize=address
endif

ifeq ($(UBSAN),1)
    CFLAGS_BUILD += -fsanitize=undefined
    LDFLAGS_UBSAN := -fsanitize=undefined
endif

# ── Dependencies (pkg-config) ────────────────────────────────────────
# yaml-glib is vendored and linked statically into libwasm-glib.
# libyaml and json-glib are the shared libraries that archive needs.
DEPS_REQUIRED := glib-2.0 gobject-2.0 gio-2.0 yaml-0.1 json-glib-1.0

define check_dep
$(if $(shell $(PKG_CONFIG) --exists $(1) && echo yes),,$(error Missing dependency: $(1). Packages: $(FEDORA_DEPS_REQUIRED)))
endef

CFLAGS_DEPS := $(shell $(PKG_CONFIG) --cflags $(DEPS_REQUIRED) 2>/dev/null)
LDFLAGS_DEPS := $(shell $(PKG_CONFIG) --libs $(DEPS_REQUIRED) 2>/dev/null)

# ── Vendored yaml-glib ───────────────────────────────────────────────
YAMLGLIB_DIR := deps/yaml-glib
YAMLGLIB_BUILD := $(YAMLGLIB_DIR)/build/$(BUILD_TYPE)
YAMLGLIB_A := $(YAMLGLIB_BUILD)/libyaml-glib-1.0.a

# ── Include paths ────────────────────────────────────────────────────
CFLAGS_INC := -I. -Isrc -I$(YAMLGLIB_DIR)/src

CFLAGS := $(CFLAGS_BASE) $(CFLAGS_BUILD) $(CFLAGS_INC) $(CFLAGS_DEPS)

# ── Linker flags ─────────────────────────────────────────────────────
LDFLAGS := $(LDFLAGS_DEPS) $(LDFLAGS_ASAN) $(LDFLAGS_UBSAN)
LDFLAGS_SHARED := -shared \
	-Wl,-soname,libwasm-glib-$(API_VERSION).so.$(SO_VERSION) \
	-Wl,--exclude-libs,ALL \
	-Wl,--no-undefined

# gwasm finds the library beside itself (build tree) and in ../lib64
# (installed Fedora layout). Debian's lib suffix is lib, detected above.
BIN_RPATH := -Wl,-rpath,'$$ORIGIN' -Wl,-rpath,'$$ORIGIN/../$(LIBDIR_SUFFIX)'

# ── Library names ────────────────────────────────────────────────────
LIB_NAME := wasm-glib-$(API_VERSION)
LIB_STATIC := lib$(LIB_NAME).a
LIB_SHARED := lib$(LIB_NAME).so
LIB_SHARED_FULL := lib$(LIB_NAME).so.$(VERSION)
LIB_SHARED_MAJOR := lib$(LIB_NAME).so.$(SO_VERSION)

# ── GIR settings ─────────────────────────────────────────────────────
GIR_NAMESPACE := WasmGlib
GIR_VERSION := $(API_VERSION)
GIR_FILE := $(GIR_NAMESPACE)-$(GIR_VERSION).gir
TYPELIB_FILE := $(GIR_NAMESPACE)-$(GIR_VERSION).typelib

# ── Test framework ───────────────────────────────────────────────────
TEST_CFLAGS := $(CFLAGS) -DWG_SOURCE_DIR=\"$(CURDIR)\"
TEST_LDFLAGS := -L$(OUTDIR) -l$(LIB_NAME) $(LDFLAGS) \
	-Wl,-rpath,$(abspath $(OUTDIR))

# ── Container image ──────────────────────────────────────────────────
BASE_IMAGE ?= registry.fedoraproject.org/fedora
BASE_IMAGE_VERSION ?= 44
IMAGE ?= quay.io/zachpodbielniak/wasm-glib
TAG ?= $(VERSION)
PLATFORM ?= linux/amd64,linux/aarch64
# Fedora has no emscripten package. The image clones this emsdk tag.
EMSCRIPTEN_VERSION ?= 6.0.13

# ── Fedora packages (reported, never installed from this file) ───────
FEDORA_DEPS_TOOLS := gcc make pkgconf-pkg-config
FEDORA_DEPS_REQUIRED := glib2-devel libyaml-devel json-glib-devel
FEDORA_DEPS_GIR := gobject-introspection-devel
# Used by the image and by `gwasm build`, not by compiling this repo.
FEDORA_DEPS_WASM := clang lld wasi-libc-devel wasi-libc-static wasmedge
# Host tools for `gwasm --container` and the image targets. Not dnf'd.
FEDORA_DEPS_CONTAINER := podman buildah

.PHONY: show-config print-deps
show-config:
	@echo "wasm-glib $(VERSION) ($(BUILD_TYPE))"
	@echo "CC       $(CC)"
	@echo "PREFIX   $(PREFIX)"
	@echo "LIBDIR   $(LIBDIR)"
	@echo "OUTDIR   $(OUTDIR)"
	@echo "IMAGE    $(IMAGE):$(TAG)"
	@echo "EMSDK    $(EMSCRIPTEN_VERSION)"

print-deps:
	@echo "Build:     $(FEDORA_DEPS_TOOLS) $(FEDORA_DEPS_REQUIRED)"
	@echo "GIR:       $(FEDORA_DEPS_GIR)"
	@echo "WASM:      $(FEDORA_DEPS_WASM)"
	@echo "Container: $(FEDORA_DEPS_CONTAINER)"
	@echo "Emscripten: emsdk $(EMSCRIPTEN_VERSION) in the image (no Fedora package)"
