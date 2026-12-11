#!/bin/sh
#
# libs.sh: build the libraries of the host that the programs of a package
# are linked with, each from its release archive with a checked SHA-256, as
# static libraries in PREFIX. A program of the package then asks the host
# for its C library and for nothing else. GNU Make, which a package ships
# as its `make`, is built the same way into `PREFIX/bin`; on Windows, whose
# libraries come from MSYS2, it is all that is built. The archives are kept
# in DIST.
#
# Usage: libs.sh PREFIX DIST JOBS

set -eu

[ "$#" -eq 3 ] || { echo 'usage: libs.sh PREFIX DIST JOBS' >&2; exit 2; }
prefix=$1
dist=$2
jobs=$3
case $prefix$dist in
*' '*) echo 'PREFIX or DIST has a space: nothing was done' >&2; exit 2 ;;
esac
case $prefix in
/*) ;;
*) echo 'PREFIX is not a path from the root: nothing was done' >&2; exit 2 ;;
esac
work=$prefix/src
mkdir -p "$work" "$dist"

# Some of the libraries go into shared ones, LLVM's and LLDB's, so all are
# compiled as code that runs at any address. The programs of the package
# find the libraries here through pkg-config and through these paths.
CFLAGS='-O2 -fPIC'
CPPFLAGS=-I$prefix/include
LDFLAGS=-L$prefix/lib
PKG_CONFIG_PATH=$prefix/lib/pkgconfig
export CFLAGS CPPFLAGS LDFLAGS PKG_CONFIG_PATH

# fetch FILE URL SHA256: URL's archive as FILE in DIST, downloaded when DIST
# lacks it and checked in any case. An archive of GNU that ftp.gnu.org does
# not give is taken through ftpmirror.gnu.org, which sends the request on
# to a mirror of GNU.
check_sum()
{
    [ -f "$1" ] && (shasum -a 256 "$1" 2> /dev/null || sha256sum "$1") | grep -q "^$2 "
}

fetch()
{
    archive=$dist/$1
    if ! check_sum "$archive" "$3"; then
        part=$(mktemp "$archive.XXXXXX")
        trap 'rm -f "$part"' EXIT
        curl -fsSL --retry 3 -o "$part" "$2" ||
            case $2 in
            https://ftp.gnu.org/*)
                curl -fsSL --retry 3 -o "$part" "https://ftpmirror.gnu.org/${2#https://ftp.gnu.org/}" ;;
            *)
                false ;;
            esac
        check_sum "$part" "$3" || { echo "Invalid SHA-256 of $archive" >&2; exit 1; }
        mv "$part" "$archive"
        trap - EXIT
    fi
}

# unpack NAME URL SHA256: an empty folder of NAME with the files of URL's
# archive
unpack()
{
    fetch "${2##*/}" "$2" "$3"
    rm -rf "$work/$1"
    mkdir -p "$work/$1"
    tar -xf "$archive" -C "$work/$1" --strip-components=1
}

# run NAME COMMAND...: the command in the folder of NAME; its output goes to
# a log, whose end is shown when the command fails
run()
{
    name=$1
    shift
    (cd "$work/$name" && "$@") >> "$work/$name.log" 2>&1 ||
        { tail -n 40 "$work/$name.log" >&2; echo "Failed to build $name" >&2; exit 1; }
}

# configured NAME URL SHA256 OPTION...: a library with a configure script
configured()
{
    name=$1
    unpack "$1" "$2" "$3"
    shift 3
    echo "$name"
    run "$name" ./configure --prefix="$prefix" --libdir="$prefix/lib" "$@"
    run "$name" make -j "$jobs"
    run "$name" make install
}

# with_meson NAME OPTION...: a library that Meson builds, unpacked already
with_meson()
{
    name=$1
    shift
    echo "$name"
    run "$name" python3 "$work/meson/meson.py" setup --prefix="$prefix" --libdir=lib \
        --buildtype=release --default-library=static --wrap-mode=nodownload "$@" build
    run "$name" python3 "$work/meson/meson.py" install -C build
}

# GNU Make, with no messages in other languages and without Guile. On
# Windows it hands a recipe to the shell in a script file, as its batch
# mode does, since its usual `sh -c` line splits a path to the shell that
# has a space in it. MSYS2 names its environment in MSYSTEM and the
# system of its programs in MINGW_CHOST, which Make's configure needs to
# build a program of Windows.
gnu_make()
{
    configured make https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz \
        dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3 \
        --disable-nls --without-guile --disable-dependency-tracking "$@"
}
if [ -n "${MSYSTEM:-}" ]; then
    gnu_make --build="$MINGW_CHOST" --host="$MINGW_CHOST" \
        CFLAGS=-O2 CPPFLAGS="$CPPFLAGS -DBATCH_MODE_ONLY_SHELL"
    rm -rf "$work"
    exit 0
fi

# zlib's configure is its own and takes neither --libdir nor --disable-shared
unpack zlib https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.xz \
    4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c
echo zlib
run zlib ./configure --prefix="$prefix" --static
run zlib make -j "$jobs"
run zlib make install

# The Python interpreter and its modules for TLS, compressed files and SQLite.
unpack openssl https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz \
    809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
run openssl ./Configure --prefix="$prefix" --libdir=lib --openssldir=/etc/ssl no-shared no-module no-tests
run openssl make -j "$jobs"
run openssl make install_sw

unpack bzip2 https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz \
    ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269
run bzip2 make -j "$jobs" CC="${CC:-cc}" CFLAGS="$CFLAGS" libbz2.a
cp "$work/bzip2/libbz2.a" "$prefix/lib/"
cp "$work/bzip2/bzlib.h" "$prefix/include/"

configured xz https://github.com/tukaani-project/xz/releases/download/v5.8.4/xz-5.8.4.tar.gz \
    0014c7886930454fe8bd4228665b51af55eeae560ea135c9c4cd33f55b2591d9 \
    --disable-shared --disable-nls
unpack sqlite https://www.sqlite.org/2026/sqlite-autoconf-3530100.tar.gz \
    83e6b2020a034e9a7ad4a72feea59e1ad52f162e09cbd26735a3ffb98359fc4f
run sqlite "${CC:-cc}" -O2 -fPIC -DSQLITE_ENABLE_COLUMN_METADATA -c sqlite3.c
run sqlite ar crs "$prefix/lib/libsqlite3.a" sqlite3.o
cp "$work/sqlite/sqlite3.h" "$work/sqlite/sqlite3ext.h" "$prefix/include/"

# LLDB reads the description of a machine's registers with libxml2
configured libxml2 https://download.gnome.org/sources/libxml2/2.15/libxml2-2.15.4.tar.xz \
    98087fd181d9070724f3fbc65c7377db03038eb92bd882374daff44940138821 \
    --disable-shared --without-python --without-zlib --without-iconv

# The screen of the emulator and of the debuggers. A terminal is described
# by the files of the host; the common ones are in the library as well, for
# a Linux host that has none. Every Mac has them, and its own `tic`, which
# would compile them, is too old for the newer descriptions.
case $(uname -s) in
Darwin) fallbacks= ;;
*) fallbacks=--with-fallbacks=xterm,xterm-256color,screen,screen-256color,tmux,tmux-256color,linux,vt100 ;;
esac
configured ncurses https://ftp.gnu.org/gnu/ncurses/ncurses-6.6.tar.gz \
    355b4cbbed880b0381a04c46617b7656e362585d52e9cf84a67e2009b749ff11 \
    --without-shared --without-debug --without-ada --without-cxx-binding \
    --without-manpages --without-progs --without-tests --disable-db-install \
    --enable-widec --disable-lib-suffixes --enable-overwrite --enable-pc-files \
    --with-pkg-config-libdir="$prefix/lib/pkgconfig" \
    --with-default-terminfo-dir=/usr/share/terminfo \
    --with-terminfo-dirs=/etc/terminfo:/lib/terminfo:/usr/share/terminfo $fallbacks

# The arithmetic of GCC and GDB
configured gmp https://ftp.gnu.org/gnu/gmp/gmp-6.3.0.tar.xz \
    a3c2b80201b89e68616f4ad30bc66aee4927c3ce50e33929ca819d5c43538898 \
    --disable-shared --with-pic
configured mpfr https://ftp.gnu.org/gnu/mpfr/mpfr-4.2.2.tar.xz \
    b67ba0383ef7e8a8563734e2e889ef5ec3c3b898a01d00fa0a6869ad81c6ce01 \
    --disable-shared --with-gmp="$prefix"
configured mpc https://ftp.gnu.org/gnu/mpc/mpc-1.3.1.tar.gz \
    ab642492f5cf882b74aa0cb730cd410a81edcdbec895183ce930e706c1c759b8 \
    --disable-shared --with-gmp="$prefix" --with-mpfr="$prefix"

# GDB reads the description of a machine's registers with expat
configured expat https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-2.11.0.tar.xz \
    61e7614b602201c28a189dafee78f5bceaee192bbde46a930752ff09cf5542fa \
    --disable-shared --without-docbook --without-examples --without-tests --without-xmlwf

# QEMU is built on glib, which needs libffi and pcre2, and draws with pixman
configured libffi https://github.com/libffi/libffi/releases/download/v3.8.3/libffi-3.8.3.tar.gz \
    ec4eced49619165c5a18a66b00a0a501250e74eb1b0e7b6547c8beabf95a98e2 \
    --disable-shared --disable-docs --disable-multi-os-directory
configured pcre2 https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.49/pcre2-10.49.tar.bz2 \
    53c156e1ba416a20da8e65395daa132da0d80e76910424caca3fcdae7831d384 \
    --disable-shared
unpack meson https://github.com/mesonbuild/meson/releases/download/1.12.1/meson-1.12.1.tar.gz \
    ab0a6ca09f8ef70c564c8241fb5a23957886a0b53fb58412b5e07eaf07dba743
# glib asks for libintl, which the C library of Linux has and macOS lacks.
# On a Mac it takes the stand-in that its own wrap file names, from the
# stand-in's release archive, and Meson finds that in its cache.
unpack glib "$GLIB_URL" "$GLIB_SHA256"
if [ "$(uname -s)" = Darwin ]; then
    fetch proxy-libintl-0.5.tar.gz https://github.com/frida/proxy-libintl/archive/refs/tags/0.5.tar.gz \
        f7a1cbd7579baaf575c66f9d99fb6295e9b0684a28b095967cfda17857595303
    mkdir -p "$work/glib/subprojects/packagecache"
    cp "$dist/proxy-libintl-0.5.tar.gz" "$work/glib/subprojects/packagecache/"
fi
with_meson glib \
    -Dtests=false -Ddocumentation=false -Dman=false -Dintrospection=disabled \
    -Dnls=disabled -Dsysprof=disabled -Dlibelf=disabled -Dlibmount=disabled \
    -Dselinux=disabled -Dxattr=false
unpack pixman "$PIXMAN_URL" "$PIXMAN_SHA256"
with_meson pixman \
    -Dtests=disabled -Ddemos=disabled -Dgtk=disabled -Dlibpng=disabled -Dopenmp=disabled

# USB and FTDI for the Tang cable. Only the static FTDI archive is installed.
configured libusb https://github.com/libusb/libusb/releases/download/v1.0.29/libusb-1.0.29.tar.bz2 \
    5977fc950f8d1395ccea9bd48c06b3f808fd3c2c961b44b0c2e6e29fc3a70a85 \
    --disable-shared --disable-udev
unpack libftdi https://www.intra2net.com/en/developer/libftdi/download/libftdi1-1.5.tar.bz2 \
    7c7091e9c86196148bd41177b4590dccb1510bfe6cea5bf7407ff194482eb049
run libftdi cmake -S . -B build -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix" \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DFTDI_EEPROM=OFF -DFTDIPP=OFF -DPYTHON_BINDINGS=OFF \
    -DBUILD_TESTS=OFF -DDOCUMENTATION=OFF -DEXAMPLES=OFF -DSTATICLIBS=ON
run libftdi cmake --build build --target ftdi1-static --parallel "$jobs"
mkdir -p "$prefix/include/libftdi1"
cp "$work/libftdi/src/ftdi.h" "$prefix/include/libftdi1/"
cp "$work/libftdi/build/src/libftdi1.a" "$prefix/lib/"
cp "$work/libftdi/build/libftdi1.pc" "$prefix/lib/pkgconfig/"

gnu_make

# A pkg-config that names, with a library, the libraries it needs in turn,
# as a link with static libraries must. It is a program of its own since
# Meson, which builds QEMU, takes the name of a program and no option, and
# asks for the version with no other option.
cat > "$prefix/bin/pkg-config-static" <<'EOF'
#!/bin/sh
[ "$1" != --version ] || exec pkg-config --version
exec pkg-config --static "$@"
EOF
chmod +x "$prefix/bin/pkg-config-static"

# The archives stay in DIST; the unpacked trees and the logs are not needed
rm -rf "$work"
