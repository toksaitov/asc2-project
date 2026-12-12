#!/bin/sh
# Build or collect one host in its native environment, one part at a time:
#
#   build-host.sh part HOST NAME              libs, runtime, qemu, gdb, tools, llvm, gcc or alm
#   build-host.sh finish HOST                 the fallback GCC of Windows and the sources
#   build-host.sh package HOST VERSION COMMIT
#
# On a Linux runner the script runs itself again in the container of the
# Linux packages, which sees the tree at /w.
set -eu
if [ "${RUNNER_OS:-}" = Linux ] && [ -z "${SDK_CONTAINER:-}" ]; then
    # A server can leave a runner's connection unanswered now and then, and
    # the curl 7.61 of the container does not retry a failed connection. A
    # curl ahead of it on PATH does, and leaves every other failure, such as
    # a missing file that a mirror may have, to the caller at once.
    mkdir -p asc2-sdk/build/curl
    cat > asc2-sdk/build/curl/curl << 'END'
#!/bin/sh
n=1
until /usr/bin/curl "$@"; do
    status=$?
    case $status in 6|7|28|35|56) ;; *) exit $status ;; esac
    [ $n -lt 5 ] || exit $status
    n=$((n + 1))
    sleep 20
done
END
    chmod +x asc2-sdk/build/curl/curl
    status=0
    docker run --rm -v "$PWD:/w" -w /w -e SDK_CONTAINER=1 -e SDK_JOBS="$(nproc)" asc2-sdk-linux \
        sh -c 'PATH=/w/asc2-sdk/build/curl:$PATH exec sh asc2-sdk/build-host.sh "$@"' build-host.sh "$@" ||
        status=$?
    sudo chown -R "$(id -u):$(id -g)" asc2-sdk/build
    exit $status
fi
action=$1
host=$2
jobs=${SDK_JOBS:-4}
case $host in
macos-*) export CC=clang CXX=clang++ MACOSX_DEPLOYMENT_TARGET=14.0 ;;
windows-*) export CC=clang CXX=clang++ STRIP=llvm-strip
    SDK_MINGW_BIN=$(cygpath -aw "$MINGW_PREFIX/bin")
    export SDK_MINGW_BIN
    ;;
esac
build=asc2-sdk/build
sdk_make()
{
    make -C asc2-sdk "$@" JOBS="$jobs" CHIP_DIR="$PWD/_chip" STRIP="${STRIP:-strip}"
}
# build_part NAME: one part; set -e does not hold in it, so each command
# that can fail says so
build_part()
{
    case $1 in
    gcc)
        # GCC assembles libgcc with the clang of the tree, which a part of
        # LLVM taken from the cache does not leave there.
        if [ ! -x asc2-llvm/build/bin/clang ] && [ ! -x asc2-llvm/build/bin/clang.exe ]; then
            sdk_make llvm || return
        fi
        if [ "$host" = windows-arm64 ]; then
            if ! sdk_make gcc; then
                mkdir -p "$build/parts/gcc" && touch "$build/parts/gcc/use-x64-gcc"
            fi
        else
            sdk_make gcc
        fi
        ;;
    *)
        sdk_make "$1"
        ;;
    esac
}
case $action in
part)
    mkdir -p "$build/parts" "$build/sources" "$build/logs"
    log=$build/logs/$3.log
    { build_part "$3" 2>&1 && echo 0 > "$log.status" || echo $? > "$log.status"; } | tee "$log"
    status=$(cat "$log.status")
    if [ "$status" != 0 ]; then
        # GitHub shows the log of a job only when the job ends, and an
        # annotation at once: the end of the part's output goes into one.
        tail -n 60 "$log" | awk -v part="$3" '
            BEGIN { printf "::error title=%s failed::", part }
            { gsub(/\r/, ""); gsub(/%/, "%25"); printf "%s%%0A", $0 }
            END { print "" }'
        exit "$status"
    fi
    ;;
finish)
    if [ "$host" = windows-x86_64 ]; then
        rm -rf "$build/fallback"
        mkdir -p "$build/fallback"
        cp -R "$build/parts/gcc" "$build/fallback/"
        python3 asc2-sdk/native.py "$build/fallback/gcc" "$build"
    fi
    python3 asc2-sdk/sources.py "$host" "$build" "$build/dist"
    ;;
package)
    sdk_make collect HOST="$host" VERSION="$3" COMMIT="$4"
    sdk_make archive HOST="$host" VERSION="$3" COMMIT="$4"
    ;;
*)
    exit 2
    ;;
esac
