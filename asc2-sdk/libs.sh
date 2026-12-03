#!/bin/sh
#
# libs.sh: build the libraries of the host that the programs of a package
# are linked with, each from its release archive with a checked SHA-256, as
# static libraries in PREFIX. A program of the package then asks the host
# for its C library and for nothing else. GNU Make, which a package ships
# as its `make`, is built the same way into `PREFIX/bin`. The archives are
# kept in DIST.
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

# unpack NAME URL SHA256: an empty folder of NAME with the files of URL's
# archive, which is downloaded when DIST lacks it and checked in any case
unpack()
{
    archive=$dist/${2##*/}
    if [ ! -f "$archive" ]; then
        curl -fsSL -o "$archive.part" "$2"
        mv "$archive.part" "$archive"
    fi
    (shasum -a 256 "$archive" 2> /dev/null || sha256sum "$archive") | grep -q "^$3 " ||
        { echo "Invalid SHA-256 of $archive" >&2; exit 1; }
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

# with_meson NAME URL SHA256 OPTION...: a library that Meson builds
with_meson()
{
    name=$1
    unpack "$1" "$2" "$3"
    shift 3
    echo "$name"
    run "$name" python3 "$work/meson/meson.py" setup --prefix="$prefix" --libdir=lib \
        --buildtype=release --default-library=static --wrap-mode=nodownload "$@" build
    run "$name" python3 "$work/meson/meson.py" install -C build
}

# zlib's configure is its own and takes neither --libdir nor --disable-shared
unpack zlib https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.xz \
    4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c
echo zlib
run zlib ./configure --prefix="$prefix" --static
run zlib make -j "$jobs"
run zlib make install

# LLDB reads the description of a machine's registers with libxml2
configured libxml2 https://download.gnome.org/sources/libxml2/2.15/libxml2-2.15.4.tar.xz \
    98087fd181d9070724f3fbc65c7377db03038eb92bd882374daff44940138821 \
    --disable-shared --without-python --without-zlib --without-iconv

# The screen of the emulator and of the debuggers. A terminal is described
# by the files of the host; the common ones are in the library as well, for
# a host that has none.
configured ncurses https://ftp.gnu.org/gnu/ncurses/ncurses-6.6.tar.gz \
    355b4cbbed880b0381a04c46617b7656e362585d52e9cf84a67e2009b749ff11 \
    --without-shared --without-debug --without-ada --without-cxx-binding \
    --without-manpages --without-progs --without-tests --disable-db-install \
    --enable-widec --disable-lib-suffixes --enable-overwrite --enable-pc-files \
    --with-pkg-config-libdir="$prefix/lib/pkgconfig" \
    --with-default-terminfo-dir=/usr/share/terminfo \
    --with-terminfo-dirs=/etc/terminfo:/lib/terminfo:/usr/share/terminfo \
    --with-fallbacks=xterm,xterm-256color,screen,screen-256color,tmux,tmux-256color,linux,vt100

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
with_meson glib https://download.gnome.org/sources/glib/2.88/glib-2.88.0.tar.xz \
    3546251ccbb3744d4bc4eb48354540e1f6200846572bab68e3a2b7b2b64dfd07 \
    -Dtests=false -Ddocumentation=false -Dman=false -Dintrospection=disabled \
    -Dnls=disabled -Dsysprof=disabled -Dlibelf=disabled -Dlibmount=disabled \
    -Dselinux=disabled -Dxattr=false
with_meson pixman https://cairographics.org/releases/pixman-0.46.4.tar.xz \
    a098c33924754ad43f981b740f6d576c70f9ed1006e12221b1845431ebce1239 \
    -Dtests=disabled -Ddemos=disabled -Dgtk=disabled -Dlibpng=disabled -Dopenmp=disabled

# GNU Make, the `make` of the package, with no messages in other languages
# and without Guile
configured make https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz \
    dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3 \
    --disable-nls --without-guile --disable-dependency-tracking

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
