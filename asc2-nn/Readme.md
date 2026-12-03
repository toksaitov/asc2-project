ASC2 Neural Networks
====================

This directory holds a library of int8 inference in C11 for ASC2: a dense layer, a convolution, ReLU, the saturation of int32 values, max pooling, and argmax. Each layer is written twice behind one interface, in plain C and on the AI accelerator of the Almurut II chip, the plain form and the array form, and the two forms give the same bytes. Two recognizers of synthetic digits run on it: three dense layers read 99.75 % of 2000 held-out pictures, and a convolution with a dense layer 99.60 %. The overview of the whole platform is in [../Readme.md](../Readme.md).

## Files

* [nn.h](nn.h): the interface, the layout of tensors and weights, the contract of the requantization, and the bounds of the sums
* [array.h](array.h): what the array forms share: the loads of whole words, the larger of four bytes at once, the requantization in 32-bit words, and the matrix times a vector on the accelerator
* [dense.c](dense.c), [conv.c](conv.c), [act.c](act.c), [pool.c](pool.c), [argmax.c](argmax.c): one kind of layer each, the array form under `#ifdef ALM_ARRAY`
* [test/](test/): a test program per layer, [test.h](test/test.h) that they share, and [check.sh](test/check.sh) that runs them
* [Makefile](Makefile): the builds and `make check`
* [model/](model/): [train.py](model/train.py), which trains the two models of the digit recognizers and needs Python 3 with NumPy, and the weights and expected answers it writes, which are checked in, so the build needs no Python
* [digits/](digits/): the recognizers, `digits` of three dense layers and `digits_conv` of a convolution and a dense layer, their rules in [digits.mk](digits/digits.mk), and [check.sh](digits/check.sh), which runs them

## Interface

`nn.h` states every rule a caller must keep; this is the short form.

* A tensor is int8, row-major; a picture of several channels is CHW.
* Every vector, picture and row of weights starts at an address that is a multiple of 4 and is followed by zeros up to a multiple of 4 bytes. Declare a buffer `_Alignas(4)`, and give a matrix the stride `nn_pad4(n)` from row to row. A misaligned word traps on the machine.
* A layer's output is written with its zero tail, so it can be the next layer's input at once: a dense layer of 10 outputs writes 12 bytes.
* A layer adds int32 products and an int32 bias, then requantizes: the sum times a multiplier of 31 bits, in 64 bits, shifted right by 0 to 31, rounded half away from zero, and saturated to int8. ReLU comes after the requantization. argmax returns the lowest index of equal values.

A dense layer of 300 inputs and 10 outputs:

```c
_Alignas(4) static int8_t w[10 * NN_PAD4(300)];   // row i at w + i * nn_pad4(300)
_Alignas(4) static int8_t x[NN_PAD4(300)];
_Alignas(4) static int8_t y[NN_PAD4(10)];
static int32_t bias[10];

nn_dense(w, bias, (nn_scale_t) { 1518500250, 31 }, x, 300, y, 10);
nn_relu(y, 10);
int digit = nn_argmax(y, 10);
```

## Two Forms

A layer file built with `-DALM_ARRAY` uses the builtins of `alm_array.h` that clang provides; built without it, the file is plain C that any compiler takes.

* `dense.c` sends three rows of weights to `w0`-`w2` and the same word of the input to `x0`-`x2`, and `dotm` adds four products to each of three sums at once. The rows that are left over go one at a time through `dotv`, twelve products a step. Both paths are `nn_matvec` in `array.h`.
* `conv.c` keeps the weights of one output channel on the accelerator while its windows pass, when the window has no more rows than the accelerator: a row of up to three channels and lines of the window, as `in.c * k <= 3`, goes to one of `w0`-`w2`, and each line of the input comes in as a word that takes one new byte a place, so one `dotv` gives a sum. Other windows it copies into a vector (im2col) and runs `nn_matvec` on, three output channels a pass. The array form requantizes in 32-bit words (`nn_rescale` in `array.h`), with the bytes of `nn_requant`.
* `act.c` clamps with `ssat` and, for ReLU, `usat`.
* `pool.c` and `argmax.c` take the larger of four signed bytes in one register with a few logical operations and a subtraction, with no need of the accelerator.

`xsh` moves the inputs of the accelerator along by one byte while the weights stay, so it suits a filter over one stream of bytes: a row of a picture with a window of up to twelve values, or a one-dimensional signal. A window of several lines is several streams, each a line of the picture, which one `xsh` cannot move apart, so the convolution moves each line along in a register of its own and sets `x0`-`x2` from them.

## Building and Testing

The machine's builds need clang for Alm, which `make` in [../asc2-llvm/](../asc2-llvm) builds. `make` here builds the plain and the array form of every test for the machine and the plain form for this computer; `make check` runs them:

```sh
make -C ../asc2-llvm
make check
```

`check.sh` runs each test in the plain form on this computer, which is the reference, and in both forms on `asc_reftrace`, and compares the bytes. It prints one line a layer:

```text
passed: dense (85 shapes, plain and array equal to the host)
```

`sh test/check.sh conv pool` runs only the tests named.

* Each test draws its shapes and values from xorshift32 with a fixed seed, so every machine sees the same numbers, and adds the boundary cases by hand: the largest sums that `nn.h` allows, shifts 0 and 31, ties of the rounding.
* This computer builds with its own `cc` and `-fsigned-char`. `-m32` would be closer to the machine, but many 64-bit computers have no 32-bit C library; the library uses only the types of `stdint.h` and takes the product of the requantization in `int64_t`, so the widths agree.
* A run on `asc_reftrace` stops after 200 million instructions. The plain dense test is the longest, at about 56 million, mostly in drawing random numbers, since the machine divides in software.

`digits/digits.mk` adds the recognizers' own targets to the `Makefile`. `make digits-check` and `make digits-conv-check` run `digits` and `digits_conv` on this computer and in both forms on `asc_reftrace`, and compare each output with the answers of the int8 model in Python, `model/expected.txt` and `model/conv_expected.txt`:

```text
passed: digits_conv (array, right: 20 of 20)
```

## Convolutional Recognizer

`python3 -I model/train.py --conv` trains the second model on the pictures of the first and writes `model/conv_weights.c`, `model/conv_weights.h` and `model/conv_expected.txt`; `--check` compares them with the files instead, and both print the accuracy on the 2000 held-out pictures. `digits_conv.c` runs it with `nn_conv`, `nn_relu`, `nn_maxpool`, `nn_dense` and `nn_argmax`:

| Layer                  | Output         | Weights |
|------------------------|----------------|---------|
| convolution, 5 x 5     | 16 x 12 x 12   | 400     |
| ReLU                   | 16 x 12 x 12   |         |
| max pooling, 2 x 2     | 16 x 6 x 6     |         |
| dense                  | 10             | 5760    |

Its float model reads 99.65 % of the held-out pictures and its int8 model 99.60 %; the three dense layers of `digits` read 99.75 % in int8 with 18752 weights. The shape is the one of those tried that misses fewest held-out pictures in int8, and it keeps them well inside the bound of 99 % that `--check` sets. A window of 3 x 3 needs about half the products but misses 17 pictures at 16 channels, 3 short of the bound, and fewer channels miss more:

| Window | Channels | int8 accuracy | Missed of 2000 | Products a picture |
|--------|----------|---------------|----------------|--------------------|
| 3 x 3  | 4        | 96.95 %       | 61             | 9016               |
| 3 x 3  | 8        | 97.70 %       | 46             | 18032              |
| 3 x 3  | 12       | 98.95 %       | 21             | 27048              |
| 3 x 3  | 16       | 99.15 %       | 17             | 36064              |
| 3 x 3  | 24       | 99.25 %       | 15             | 54096              |
| 5 x 5  | 8        | 98.75 %       | 25             | 31680              |
| 5 x 5  | 12       | 98.60 %       | 28             | 47520              |
| 5 x 5  | 16       | 99.60 %       | 8              | 63360              |

The window of 5 x 5 also leaves fewer values to the dense layer, 576 against 784 for 3 x 3, so that layer is smaller.

## Gain

`make nn-suite` in [../asc2-tests/](../asc2-tests/) counts what one unit of work costs in each form on `asc_reftrace`, and `make nn` in [../asc2-tests/chip/](../asc2-tests/chip/) counts its clocks on the simulated chip, both with the instruction cache on. A unit is one call of the job. The routine `measure` of [../asc2-tests/nn/start.s](../asc2-tests/nn/start.s) empties the instruction cache and calls the job; `asc_reftrace` and the chip's `asc_trace` both count the call with `-j`, from the fetch of the first instruction of the job to its `ret`. The count holds the job's own frame and the fetches that fill the cache once, and nothing of the start of the program, of `measure` or of the printing of the answer. On the chip the call must retire as many instructions as on `asc_reftrace`. The marks `[` and `]` that `measure` prints on the console only frame the run, and the clocks of the call must fit between them. No empty job is measured: with `-j` there is nothing to take away. The jobs are in [../asc2-tests/nn/measure.c](../asc2-tests/nn/measure.c): the first dense layer of the digit recognizer, a convolution of a test picture to eight channels by windows of 3 x 3, the whole recognizer on one picture, and the whole convolutional recognizer on one picture. Each line gives the plain form, the array form and how many times fewer the array form needs:

| Job                               | Retired instructions        | Bus requests                | Clocks, answer at once         | Clocks, answer after 4 clocks  |
|-----------------------------------|-----------------------------|-----------------------------|--------------------------------|--------------------------------|
| dense layer, 256 to 64            | 161718, 45943, 3.5x         | 52317, 28080, 1.9x          | 4375395, 2021779, 2.2x         | 6066623, 3035891, 2.0x         |
| convolution, 16x16 by 3x3, 1 to 8 | 569319, 166299, 3.4x        | 577214, 209407, 2.8x        | 35768347, 12491397, 2.9x       | 54840147, 19129129, 2.9x       |
| recognizer, 3 dense layers        | 193394, 61146, 3.2x         | 70250, 43097, 1.6x          | 5630488, 2967145, 1.9x         | 7907416, 4485001, 1.8x         |
| recognizer, convolution and dense | 1400874, 772378, 1.8x       | 969894, 832804, 1.2x        | 64279969, 51423463, 1.3x       | 96272429, 79101911, 1.2x       |

The bus requests and the clocks also depend, by some hundreds, on where the code lies against the four lines of the instruction cache; the retired instructions do not. With 16 bytes more ahead of the jobs, the array convolution takes 209967 bus requests instead of 209407, and its gain in them is 2.7x.

The dense layers gain most: the plain form retires about ten instructions for each product, the array form about three, and a step of `dotm` does twelve products. The clocks gain less than the instructions, since the array form still reads every weight from memory over the bus, a word for four products. The convolution gains as much in instructions, but for another reason: a window of one channel holds only nine products, so an output of the plain form takes about 360 instructions, few of them for the products, and most for the addresses of the window and the requantization, whose product of 64 bits the machine computes in calls. The array form keeps the weights in place, moves each line of the window along by one byte, and requantizes in 32-bit words, about 100 instructions an output. Of these, about 45 go to the requantization and 15 to the words of the window; the accelerator itself takes four.

The convolutional recognizer gains least. Its convolution does 57600 of the 63360 products of a picture, and its window of 5 x 5 is too large to keep on the accelerator, as `in.c * k` is 5: the array form copies each of the 144 windows into a vector a byte at a time and runs `nn_matvec` on it for the 16 channels.
