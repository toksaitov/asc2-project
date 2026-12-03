# Under the GNU General Public License v2 or later, as QEMU is.
# SPDX-License-Identifier: GPL-2.0-or-later
#
# QEMU needs glib and pixman. They are the host's when pkg-config finds
# both; otherwise they are built here from their release archives and
# installed into `build/deps`, which QEMU's configure is pointed at.
# `make BUILD_DEPS=yes` builds them even when the host has its own.
#
# They are built with the meson that QEMU's archive carries as a wheel,
# installed into a virtual environment of Python, so that the host needs
# no meson. glib takes pcre2, libffi and zlib from the host: the wraps of
# its subprojects that would download them are not the projects' own
# releases, so meson runs with `--wrap-mode=nodownload` and stops with
# the name of the one that is missing.

GLIB_VERSION=2.88.0
GLIB_TARBALL=glib-$(GLIB_VERSION).tar.xz
GLIB_SHA256=3546251ccbb3744d4bc4eb48354540e1f6200846572bab68e3a2b7b2b64dfd07
GLIB_URL=https://download.gnome.org/sources/glib/2.88/$(GLIB_TARBALL)

# cairographics.org gives the SHA-512 of the archive; this is the SHA-256
# of the archive that matched it.
PIXMAN_VERSION=0.46.4
PIXMAN_TARBALL=pixman-$(PIXMAN_VERSION).tar.xz
PIXMAN_SHA256=a098c33924754ad43f981b740f6d576c70f9ed1006e12221b1845431ebce1239
PIXMAN_URL=https://cairographics.org/releases/$(PIXMAN_TARBALL)

DEPS=$(BUILD)/deps
MESON=$(DEPS)/venv/bin/meson

# The oldest versions that QEMU's meson.build accepts.
BUILD_DEPS?=$(shell pkg-config --exists 'glib-2.0 >= 2.66.0' \
                                         'pixman-1 >= 0.21.8' || echo yes)

# Only what QEMU links is built: no tests, documents or translations.
GLIB_OPTIONS=-Dtests=false -Ddocumentation=false -Dman=false \
             -Dintrospection=disabled -Dnls=disabled -Dsysprof=disabled \
             -Dlibelf=disabled -Dlibmount=disabled -Dselinux=disabled \
             -Dxattr=false
PIXMAN_OPTIONS=-Dtests=disabled -Ddemos=disabled -Dgtk=disabled \
               -Dlibpng=disabled -Dopenmp=disabled

ifeq ($(BUILD_DEPS),yes)
# The libraries are shared, and the programs find them by their rpath.
DEPS_BUILT=$(DEPS)/glib.built $(DEPS)/pixman.built
CONFIGURE_ENV=PKG_CONFIG_PATH=$(abspath $(DEPS))/lib/pkgconfig
CONFIGURE_FLAGS+=--extra-ldflags=-Wl,-rpath,$(abspath $(DEPS))/lib
endif

$(MESON): | $(SRC)/.patched
	rm -rf "$(DEPS)/venv"
	python3 -m venv $(DEPS)/venv
	$(DEPS)/venv/bin/pip install -q --no-index \
	    $(SRC)/python/wheels/meson-*.whl

$(DIST)/$(GLIB_TARBALL):
	$(call download,$(GLIB_URL),$(GLIB_SHA256))

$(DIST)/$(PIXMAN_TARBALL):
	$(call download,$(PIXMAN_URL),$(PIXMAN_SHA256))

# Each library is unpacked into build/deps/src, compiled in build/deps/obj
# and installed into build/deps.
$(DEPS)/glib.built: $(DIST)/$(GLIB_TARBALL) $(MESON) deps.mk
	$(call check,$(DIST)/$(GLIB_TARBALL),$(GLIB_SHA256)) || \
	    { echo "Invalid SHA-256 of $(DIST)/$(GLIB_TARBALL)" >&2; exit 1; }
	rm -rf "$(DEPS)/src/glib" "$(DEPS)/obj/glib"
	mkdir -p $(DEPS)/src/glib
	tar -xJf $(DIST)/$(GLIB_TARBALL) -C $(DEPS)/src/glib --strip-components=1
	$(MESON) setup --prefix=$(abspath $(DEPS)) --libdir=lib \
	    --buildtype=release --wrap-mode=nodownload $(GLIB_OPTIONS) \
	    $(DEPS)/obj/glib $(DEPS)/src/glib
	ninja -C $(DEPS)/obj/glib -j $(JOBS) install
	touch $@

$(DEPS)/pixman.built: $(DIST)/$(PIXMAN_TARBALL) $(MESON) deps.mk
	$(call check,$(DIST)/$(PIXMAN_TARBALL),$(PIXMAN_SHA256)) || \
	    { echo "Invalid SHA-256 of $(DIST)/$(PIXMAN_TARBALL)" >&2; exit 1; }
	rm -rf "$(DEPS)/src/pixman" "$(DEPS)/obj/pixman"
	mkdir -p $(DEPS)/src/pixman
	tar -xJf $(DIST)/$(PIXMAN_TARBALL) -C $(DEPS)/src/pixman --strip-components=1
	$(MESON) setup --prefix=$(abspath $(DEPS)) --libdir=lib \
	    --buildtype=release --wrap-mode=nodownload $(PIXMAN_OPTIONS) \
	    $(DEPS)/obj/pixman $(DEPS)/src/pixman
	ninja -C $(DEPS)/obj/pixman -j $(JOBS) install
	touch $@

# A removal above puts DEPS before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(DEPS)),1)
$(error DEPS is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(DEPS)" "$(strip $(DEPS))"
$(error DEPS has a space around it, which a removal would split: nothing was done)
endif
