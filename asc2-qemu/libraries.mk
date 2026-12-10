# The QEMU build and the SDK use the same source archives.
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
