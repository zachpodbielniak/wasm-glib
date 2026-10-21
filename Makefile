# Makefile - wasm-glib
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later
#
#   make                 build libwasm-glib and gwasm
#   make tests           build and run the hermetic suite
#   make gir             WasmGlib-1.0.gir and typelib
#   make build-container image quay.io/zachpodbielniak/wasm-glib:$(VERSION)
#   make push-container  push that tag
#   make clean           this build type only; never `make -j clean all`

.DEFAULT_GOAL := all

include config.mk

SKIP_DEP_CHECK_TARGETS := help print-deps show-config clean clean-all \
	build-container push-container
ifeq ($(filter $(SKIP_DEP_CHECK_TARGETS),$(MAKECMDGOALS)),)
$(foreach dep,$(DEPS_REQUIRED),$(call check_dep,$(dep)))
endif

# ── Sources ──────────────────────────────────────────────────────────
# Explicit lists. A new file is added here on purpose.

LIB_SRCS := \
	src/wg-error.c \
	src/wg-enums.c \
	src/wg-target.c \
	src/wg-toolchain.c \
	src/wg-spec.c \
	src/wg-plan.c \
	src/wg-builder.c

LIB_HDRS_PUBLIC := \
	src/wasm-glib.h \
	src/wg-error.h \
	src/wg-enums.h \
	src/wg-target.h \
	src/wg-toolchain.h \
	src/wg-spec.h \
	src/wg-plan.h \
	src/wg-builder.h

MAIN_SRC := src/main.c

TEST_SRCS := \
	tests/test-spec.c \
	tests/test-plan.c \
	tests/test-build.c \
	tests/test-cli.c

LIB_OBJS := $(patsubst src/%.c,$(OBJDIR)/%.o,$(LIB_SRCS))
MAIN_OBJ := $(OBJDIR)/main.o
TEST_OBJS := $(patsubst tests/%.c,$(OBJDIR)/tests/%.o,$(TEST_SRCS))
TEST_BINS := $(patsubst tests/%.c,$(OUTDIR)/%,$(TEST_SRCS))

include rules.mk

$(LIB_OBJS) $(MAIN_OBJ): src/wg-version.h

# ── Targets ──────────────────────────────────────────────────────────

.PHONY: all lib bin gir tests test example example-browser example-gobject example-gobject-sysroot container-build help

all: src/wg-version.h lib bin $(OUTDIR)/wasm-glib-$(API_VERSION).pc

lib: src/wg-version.h \
	$(OUTDIR)/$(LIB_STATIC) \
	$(OUTDIR)/$(LIB_SHARED_FULL)

bin: $(OUTDIR)/$(BIN_NAME)

gir: $(OUTDIR)/$(GIR_FILE) $(OUTDIR)/$(TYPELIB_FILE)

$(OUTDIR)/test-%: $(OBJDIR)/tests/test-%.o $(OUTDIR)/$(LIB_SHARED_FULL)
	$(CC) -o $@ $(OBJDIR)/tests/test-$*.o $(TEST_LDFLAGS)

# `tests` builds and runs. `test` is the same target.
tests test: lib bin $(TEST_BINS)
	@failed=0; total=0; passed=0; \
	for t in $(TEST_BINS); do \
		total=$$((total + 1)); \
		echo "  Running $$(basename $$t)..."; \
		if LD_LIBRARY_PATH=$(abspath $(OUTDIR)) \
			WG_GWASM=$(abspath $(OUTDIR)/$(BIN_NAME)) \
			$$t; then \
			passed=$$((passed + 1)); \
		else \
			failed=$$((failed + 1)); \
		fi; \
	done; \
	echo "Test binaries passed: $$passed, failed: $$failed"; \
	test $$failed -eq 0

# Opt-in. Needs clang, lld, wasi-libc-devel and wasi-libc-static.
example: $(OUTDIR)/$(BIN_NAME)
	WASI_SYSROOT=/usr/wasm32-wasi $(OUTDIR)/$(BIN_NAME) build examples/hello/wasi-spec.yaml

# Opt-in. Needs the image: emcc is not on the host. emcc writes hello.html.
example-browser: $(OUTDIR)/$(BIN_NAME)
	$(OUTDIR)/$(BIN_NAME) --container build examples/hello/wasm-spec.yaml

# Opt-in. Static emscripten GLib is not in the image. The script downloads
# zlib, libffi, and a patched GLib into examples/gobject/sysroot.
# Fedora packages, installed in the container: meson ninja-build curl patch xz
example-gobject-sysroot:
	podman run --rm --entrypoint bash \
		-v "$(CURDIR)/examples/gobject:$(CURDIR)/examples/gobject:Z" \
		-w "$(CURDIR)/examples/gobject" \
		$(IMAGE):$(TAG) \
		-c 'dnf install -y --setopt=install_weak_deps=False meson ninja-build curl patch xz && ./build-sysroot.sh'

example-gobject: $(OUTDIR)/$(BIN_NAME)
	@test -f examples/gobject/sysroot/lib/pkgconfig/gobject-2.0.pc || { \
		echo "missing examples/gobject/sysroot; run make example-gobject-sysroot" >&2; \
		exit 1; }
	$(OUTDIR)/$(BIN_NAME) --container build examples/gobject/wasm-spec.yaml

# Opt-in. Builds SPEC inside the image. No host clang. Image from
# `make build-container`, or a pulled quay.io tag of the same version.
SPEC ?= examples/hello/wasm-spec.yaml
container-build: $(OUTDIR)/$(BIN_NAME)
	$(OUTDIR)/$(BIN_NAME) --container build $(SPEC)

help:
	@echo "wasm-glib $(VERSION) — gwasm and libwasm-glib"
	@echo ""
	@echo "  make                 build the library and gwasm"
	@echo "  make tests           build and run the hermetic suite"
	@echo "  make gir             GObject Introspection data"
	@echo "  make example         compile examples/hello/wasi-spec.yaml (needs the WASI toolchain)"
	@echo "  make example-browser compile examples/hello/wasm-spec.yaml to HTML (needs the image)"
	@echo "  make example-gobject-sysroot  build the emscripten GLib sysroot (needs the image)"
	@echo "  make example-gobject compile examples/gobject/wasm-spec.yaml (needs that sysroot)"
	@echo "  make container-build build SPEC inside the image (default: examples/hello/wasm-spec.yaml)"
	@echo "  make print-deps      print Fedora package names"
	@echo "  make build-container build $(IMAGE):$(TAG)"
	@echo "  make push-container  push $(IMAGE):$(TAG)"
	@echo "  make clean           remove this build type"
	@echo ""
	@echo "DEBUG=1 ASAN=1 UBSAN=1 BUILD_GIR=1 are optional."

# ── Container ────────────────────────────────────────────────────────
# fedora:44, tagged with the version in config.mk.
# buildah drives the multi-arch manifest (x86_64 and aarch64).

.PHONY: build-container push-container

build-container:
	buildah manifest rm $(IMAGE):$(TAG) 2>/dev/null || true
	buildah manifest create $(IMAGE):$(TAG)
	buildah bud \
		--platform $(PLATFORM) \
		--manifest $(IMAGE):$(TAG) \
		--build-arg BASE_IMAGE=$(BASE_IMAGE) \
		--build-arg BASE_IMAGE_VERSION=$(BASE_IMAGE_VERSION) \
		--build-arg VERSION=$(VERSION) \
		--build-arg EMSCRIPTEN_VERSION=$(EMSCRIPTEN_VERSION) \
		-f Containerfile \
		.

push-container:
	buildah manifest push --all $(IMAGE):$(TAG) docker://$(IMAGE):$(TAG)

-include $(wildcard $(OBJDIR)/*.d) $(wildcard $(OBJDIR)/tests/*.d)
