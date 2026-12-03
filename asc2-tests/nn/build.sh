#!/bin/sh
# Builds the programs of the inference suite in build/nn: digits and
# digits_conv with the instruction cache on, and each job of nn/measure.c,
# in the plain form and the array form of the layers and for this computer.
# The layers and the objects of digits are those that `make` in ../asc2-nn
# builds; run it by `make nn-images`.

set -eu

cd "$(dirname "$0")/.."

ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
NN_DIR=../asc2-nn
LLVM_DIR=../asc2-llvm
CLANG="$LLVM_DIR/build/bin/clang --target=alm -O2 -ffreestanding"
CLANG_RT=$LLVM_DIR/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
LDFLAGS="-nostdlib -Wl,-T,$LLVM_DIR/test/link/firmware.ld"
CFLAGS="-std=c11 -Wall -Wextra -Werror -I$NN_DIR -I$NN_DIR/model -Ic"
HOST_CC=cc
HOST_CFLAGS="$CFLAGS -O2 -fsigned-char"
BUILD_DIR=build/nn

LAYERS="dense conv act pool argmax"
JOBS="dense conv picture convnet" # JOB 1 to 4 of nn/measure.c

# The objects of the layers in a form: plain, array or host
layers_of()
{
    for layer in $LAYERS; do
        printf '%s ' "$NN_DIR/build/$1/$layer.o"
    done
}

# Links a program of the machine and makes its image: OUT OBJECT...
link()
{
    out=$1
    shift
    $CLANG $LDFLAGS -o "$out.elf" "$BUILD_DIR/start.o" "$@" \
        "$NN_DIR/build/out.o" "$NN_DIR/build/console.o" "$CLANG_RT"
    $ELF2FW "$out.elf" "$out.bin"
}

mkdir -p "$BUILD_DIR/plain" "$BUILD_DIR/array" "$BUILD_DIR/host"
$ASA -c nn/start.s "$BUILD_DIR/start.o"

for form in plain array; do
    link "$BUILD_DIR/$form/digits" "$NN_DIR/build/digits/digits.o" \
        "$NN_DIR/build/digits/weights.o" $(layers_of $form)
    link "$BUILD_DIR/$form/digits_conv" "$NN_DIR/build/digits/digits_conv.o" \
        "$NN_DIR/build/digits/conv_weights.o" "$NN_DIR/build/digits/weights.o" \
        $(layers_of $form)
done

job=1
for name in $JOBS; do
    object=$BUILD_DIR/$name.o
    $CLANG $CFLAGS -DJOB=$job -c -o "$object" nn/measure.c
    for form in plain array; do
        link "$BUILD_DIR/$form/$name" "$object" \
            "$NN_DIR/build/digits/weights.o" "$NN_DIR/build/digits/conv_weights.o" \
            $(layers_of $form)
    done
    $HOST_CC $HOST_CFLAGS -DJOB=$job -o "$BUILD_DIR/host/$name" \
        nn/measure.c "$NN_DIR/model/weights.c" "$NN_DIR/model/conv_weights.c" $(layers_of host) \
        "$NN_DIR/build/host/out.o" "$NN_DIR/build/host/host.o"
    job=$((job + 1))
done
