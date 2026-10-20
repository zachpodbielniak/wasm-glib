# rules.mk - wasm-glib build rules
#
# Copyright (C) 2026 Zach Podbielniak
# SPDX-License-Identifier: AGPL-3.0-or-later

# ── Generated version header ─────────────────────────────────────────

src/wg-version.h: src/wg-version.h.in config.mk
	sed \
		-e 's|@WG_VERSION_MAJOR@|$(VERSION_MAJOR)|g' \
		-e 's|@WG_VERSION_MINOR@|$(VERSION_MINOR)|g' \
		-e 's|@WG_VERSION_MICRO@|$(VERSION_MICRO)|g' \
		-e 's|@WG_VERSION@|$(VERSION)|g' \
		$< > $@

# ── Vendored yaml-glib static archive ────────────────────────────────
# Built with yaml-glib's own makefile so its warning flags stay there.
# The archive is absorbed into libwasm-glib.so at link time.

$(YAMLGLIB_A):
	$(MAKE) -C $(YAMLGLIB_DIR) \
		DEBUG=$(DEBUG) ASAN=$(ASAN) UBSAN=$(UBSAN) \
		BUILD_EXAMPLES=0 BUILD_GIR=0 \
		lib

# ── Objects ──────────────────────────────────────────────────────────

$(OBJDIR)/%.o: src/%.c src/wg-version.h | $(OBJDIR)
	@$(MKDIR_P) $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/tests/%.o: tests/%.c src/wg-version.h | $(OBJDIR)
	@$(MKDIR_P) $(dir $@)
	$(CC) $(TEST_CFLAGS) -MMD -MP -c $< -o $@

.PRECIOUS: $(OBJDIR)/tests/%.o

# ── Libraries ────────────────────────────────────────────────────────

$(OUTDIR)/$(LIB_STATIC): $(LIB_OBJS) | $(OUTDIR)
	$(AR) rcs $@ $(LIB_OBJS)

$(OUTDIR)/$(LIB_SHARED_FULL): $(LIB_OBJS) $(YAMLGLIB_A) | $(OUTDIR)
	$(CC) $(LDFLAGS_SHARED) -o $@ $(LIB_OBJS) $(YAMLGLIB_A) $(LDFLAGS)
	cd $(OUTDIR) && ln -sf $(LIB_SHARED_FULL) $(LIB_SHARED_MAJOR)
	cd $(OUTDIR) && ln -sf $(LIB_SHARED_MAJOR) $(LIB_SHARED)

# ── gwasm ────────────────────────────────────────────────────────────

$(OUTDIR)/$(BIN_NAME): $(MAIN_OBJ) $(OUTDIR)/$(LIB_SHARED_FULL)
	$(CC) -o $@ $(MAIN_OBJ) -L$(OUTDIR) -l$(LIB_NAME) $(LDFLAGS) $(BIN_RPATH)

# ── pkg-config ───────────────────────────────────────────────────────

$(OUTDIR)/wasm-glib-$(API_VERSION).pc: wasm-glib-$(API_VERSION).pc.in | $(OUTDIR)
	sed \
		-e 's|@PREFIX@|$(PREFIX)|g' \
		-e 's|@LIBDIR@|$(LIBDIR)|g' \
		-e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' \
		-e 's|@VERSION@|$(VERSION)|g' \
		-e 's|@API_VERSION@|$(API_VERSION)|g' \
		$< > $@

# ── GIR ──────────────────────────────────────────────────────────────
# Scanner flags are not compiler flags. Public headers only.

$(OUTDIR)/$(GIR_FILE): $(LIB_SRCS) $(LIB_HDRS_PUBLIC) $(OUTDIR)/$(LIB_SHARED_FULL)
	$(GIR_SCANNER) \
		--namespace=$(GIR_NAMESPACE) \
		--identifier-prefix=Wg \
		--symbol-prefix=wg \
		--nsversion=$(GIR_VERSION) \
		--library=$(LIB_NAME) \
		--library-path=$(OUTDIR) \
		--include=GLib-2.0 \
		--include=GObject-2.0 \
		--include=Gio-2.0 \
		--pkg=glib-2.0 \
		--pkg=gobject-2.0 \
		--pkg=gio-2.0 \
		--c-include="wasm-glib.h" \
		--warn-all \
		-Isrc \
		--output=$@ \
		$(LIB_HDRS_PUBLIC) $(LIB_SRCS)

$(OUTDIR)/$(TYPELIB_FILE): $(OUTDIR)/$(GIR_FILE)
	$(GIR_COMPILER) --output=$@ $<

# ── Directories ──────────────────────────────────────────────────────

$(OBJDIR):
	@$(MKDIR_P) $(OBJDIR)/tests

$(OUTDIR):
	@$(MKDIR_P) $(OUTDIR)

# ── Clean ────────────────────────────────────────────────────────────

.PHONY: clean clean-all

clean:
	rm -rf $(BUILDDIR)/$(BUILD_TYPE)
	rm -f src/wg-version.h

clean-all:
	rm -rf $(BUILDDIR)
	rm -f src/wg-version.h
	$(MAKE) -C $(YAMLGLIB_DIR) clean-all

# ── Install ──────────────────────────────────────────────────────────

.PHONY: install install-lib install-bin install-headers install-pc install-gir uninstall

install: install-lib install-bin install-headers install-pc
ifeq ($(BUILD_GIR),1)
install: install-gir
endif

install-lib: $(OUTDIR)/$(LIB_STATIC) $(OUTDIR)/$(LIB_SHARED_FULL)
	$(MKDIR_P) $(DESTDIR)$(LIBDIR)
	$(INSTALL_DATA) $(OUTDIR)/$(LIB_STATIC) $(DESTDIR)$(LIBDIR)/
	$(INSTALL_PROGRAM) $(OUTDIR)/$(LIB_SHARED_FULL) $(DESTDIR)$(LIBDIR)/
	cd $(DESTDIR)$(LIBDIR) && ln -sf $(LIB_SHARED_FULL) $(LIB_SHARED_MAJOR)
	cd $(DESTDIR)$(LIBDIR) && ln -sf $(LIB_SHARED_MAJOR) $(LIB_SHARED)

install-bin: $(OUTDIR)/$(BIN_NAME)
	$(MKDIR_P) $(DESTDIR)$(BINDIR)
	$(INSTALL_PROGRAM) $(OUTDIR)/$(BIN_NAME) $(DESTDIR)$(BINDIR)/$(BIN_NAME)

install-headers: src/wg-version.h
	$(MKDIR_P) $(DESTDIR)$(INCLUDEDIR)/wasm-glib
	@for hdr in $(LIB_HDRS_PUBLIC) src/wg-version.h; do \
		$(INSTALL_DATA) "$$hdr" $(DESTDIR)$(INCLUDEDIR)/wasm-glib/; \
	done

install-pc: $(OUTDIR)/wasm-glib-$(API_VERSION).pc
	$(MKDIR_P) $(DESTDIR)$(PKGCONFIGDIR)
	$(INSTALL_DATA) $(OUTDIR)/wasm-glib-$(API_VERSION).pc $(DESTDIR)$(PKGCONFIGDIR)/

install-gir: $(OUTDIR)/$(GIR_FILE) $(OUTDIR)/$(TYPELIB_FILE)
	$(MKDIR_P) $(DESTDIR)$(GIRDIR) $(DESTDIR)$(TYPELIBDIR)
	$(INSTALL_DATA) $(OUTDIR)/$(GIR_FILE) $(DESTDIR)$(GIRDIR)/
	$(INSTALL_DATA) $(OUTDIR)/$(TYPELIB_FILE) $(DESTDIR)$(TYPELIBDIR)/

uninstall:
	rm -f $(DESTDIR)$(LIBDIR)/$(LIB_STATIC)
	rm -f $(DESTDIR)$(LIBDIR)/$(LIB_SHARED_FULL)
	rm -f $(DESTDIR)$(LIBDIR)/$(LIB_SHARED_MAJOR)
	rm -f $(DESTDIR)$(LIBDIR)/$(LIB_SHARED)
	rm -f $(DESTDIR)$(BINDIR)/$(BIN_NAME)
	rm -rf $(DESTDIR)$(INCLUDEDIR)/wasm-glib
	rm -f $(DESTDIR)$(PKGCONFIGDIR)/wasm-glib-$(API_VERSION).pc
	rm -f $(DESTDIR)$(GIRDIR)/$(GIR_FILE)
	rm -f $(DESTDIR)$(TYPELIBDIR)/$(TYPELIB_FILE)
