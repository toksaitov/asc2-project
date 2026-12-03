"""
Trains the digit recognizer on the console font and writes its int8 model.

The data is made, not fetched. Each picture is one of the ten digit glyphs of
the bridge's console font (`BRIDGE_FONT` in `asc2-bridge/firmware/devices.h`,
five columns of seven rows, the top pixel of a column in its bit 0), drawn
into a picture of 16 by 16 pixels at a random scale and place, with a random
strength of ink and random noise. A pixel is a byte from 0 to 127.

The network is three dense layers, 256 inputs to 64, 64 to 32 and 32 to the
ten digits, with a ReLU after the first two; the answer is the digit of the
largest output, the lowest digit on a tie. It is trained in floating point
and then quantized to int8 with one scale for each layer.

With `--conv` the script makes the second model instead, a small
convolutional network: a convolution of 5 x 5 windows from the picture to 16
channels of 12 by 12, a ReLU, max pooling of 2 x 2 windows to 16 channels of
6 by 6, and one dense layer from those 576 values to the ten digits. It is
trained on the same pictures from the same seeds, on the same grids, and
quantized in the same way.

The float training gives the same bits on every machine: every operand of a
product of matrices is rounded to a grid of a power of two, small enough that
the products and their sums are exact in a double. So no order of summation
in the library of linear algebra changes a result, and the same seeds always
give the same weights.

The int8 model is the one that runs on the machine: `y = sat(round(sum *
mult / 2^shift))`, as `nn.h` says, with the sum `W x + b` in integers. Its
answers here are the answers that `digits` must print.

The script writes `weights.c`, `weights.h` and `expected.txt` (the output of
`digits`) beside itself, or with `--conv` `conv_weights.c`, `conv_weights.h`
and `conv_expected.txt` (the output of `digits_conv`, which reads the test
pictures of `weights.c`). With `--check` it writes nothing, and exits 1
unless the three files it would write equal those beside it and the int8
model reads at least 95 % of the held-out pictures right, 99 % for the
second model. It prints both accuracies.

Usage: python3 -I train.py [--conv] [--check]
"""

import os
import re
import sys

# One thread for the library of linear algebra; it must be set before numpy loads
for name in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ[name] = "1"

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_FILE = os.path.join(HERE, "..", "..", "asc2-bridge", "firmware", "devices.h")

SIDE = 16                  # a picture is SIDE by SIDE pixels
SUB = 4                    # samples along each side of a pixel when a glyph is drawn
LAYERS = [256, 64, 32, 10] # the widths of the network, inputs first
CLASSES = 10

# The samples of each set come from a seed of their own, so no two sets share a picture
TRAIN_SEED, TRAIN_COUNT = 1, 20000
HELD_SEED, HELD_COUNT = 2, 2000
TEST_SEED, TEST_COUNT = 3, 20
INIT_SEED = 4

EPOCHS = 12
BATCH = 64
RATE = 0.001
ACCURACY_NEEDED = 0.95

# The second model: the side of a window of the convolution, its channels,
# and the side of a window of max pooling
CONV_K = 5
CONV_CHANNELS = 16
CONV_POOL = 2
CONV_OUT = SIDE - CONV_K + 1        # the convolution's output is CONV_OUT by CONV_OUT
CONV_POOLED = CONV_OUT // CONV_POOL # the pooling's output is CONV_POOLED by CONV_POOLED
CONV_FEATURES = CONV_CHANNELS * CONV_POOLED * CONV_POOLED
CONV_ACCURACY_NEEDED = 0.99

# The grids of the float training, in bits after the binary point
INPUT_BITS = 7 # a pixel q is q / 128
WEIGHT_BITS = 16
HIDDEN_BITS = 12
DELTA_BITS = 24


def fix(a, bits):
    """Rounds every value of a to a multiple of 2^-bits."""
    scale = float(1 << bits)
    return np.round(a * scale) / scale


def load_digits():
    """Returns the glyphs of 0 to 9 as an array of 10 by 7 rows by 5 columns."""
    with open(FONT_FILE) as f:
        text = f.read()

    start = text.index("BRIDGE_FONT[")
    body = text[text.index("= {", start):text.index("};", start)]
    glyphs = re.findall(r"\{\s*(0x[0-9a-f]+(?:\s*,\s*0x[0-9a-f]+){4})\s*\}", body)

    # The font begins at the space, 0x20; '0' is 0x30
    digits = np.zeros((CLASSES, 7, 5), dtype=np.uint8)
    for d in range(CLASSES):
        columns = [int(v, 16) for v in glyphs[0x30 - 0x20 + d].split(",")]
        for i, column in enumerate(columns):
            for j in range(7):
                digits[d, j, i] = (column >> j) & 1

    return digits


def make_pictures(glyphs, seed, count):
    """Returns count pictures as bytes 0 to 127, and their digits."""
    rng = np.random.default_rng(seed)
    labels = np.arange(count) % CLASSES
    rng.shuffle(labels)

    # A glyph is 1.5 to 2.2 pixels a cell, a little wider or narrower than tall
    sy = rng.uniform(1.5, 2.2, count)
    sx = sy * rng.uniform(0.85, 1.15, count)
    ox = rng.uniform(0.0, 1.0, count) * (SIDE - 5 * sx)
    oy = rng.uniform(0.0, 1.0, count) * (SIDE - 7 * sy)
    ink = rng.uniform(0.6, 1.0, count)
    noise = rng.normal(0.0, 0.1, (count, SIDE, SIDE))

    # Sample the glyph SUB by SUB times inside each pixel; the share of samples inside the ink is the pixel's coverage
    at = (np.arange(SIDE * SUB) + 0.5) / SUB
    pictures = np.zeros((count, SIDE, SIDE), dtype=np.int64)
    for first in range(0, count, 1000):
        part = slice(first, min(first + 1000, count))
        u = np.floor((at[None, :] - ox[part, None]) / sx[part, None]).astype(np.int64)
        v = np.floor((at[None, :] - oy[part, None]) / sy[part, None]).astype(np.int64)
        inside_u = (u >= 0) & (u < 5)
        inside_v = (v >= 0) & (v < 7)
        g = glyphs[labels[part]]
        n = np.arange(g.shape[0])[:, None, None]
        hit = g[n, np.clip(v, 0, 6)[:, :, None], np.clip(u, 0, 4)[:, None, :]]
        hit = hit & inside_v[:, :, None] & inside_u[:, None, :]
        cover = hit.reshape(-1, SIDE, SUB, SIDE, SUB).sum(axis=(2, 4)) / (SUB * SUB)
        light = np.clip(cover * ink[part, None, None] + noise[part], 0.0, 1.0)
        pictures[part] = np.round(light * 127)

    return pictures.reshape(count, SIDE * SIDE), labels


"""Float Network"""


def float_forward(params, x):
    """Returns the outputs of every layer for inputs x, the first the inputs."""
    outputs = [x]
    for k, (w, b) in enumerate(params):
        z = outputs[-1] @ w.T + b
        if k < len(params) - 1:
            z = fix(np.maximum(z, 0.0), HIDDEN_BITS)
        outputs.append(z)
    return outputs


def softmax(z):
    """Returns the probabilities of logits z, summed column by column so the order is fixed."""
    e = np.exp(z - z.max(axis=1, keepdims=True))
    total = e[:, 0].copy()
    for c in range(1, CLASSES):
        total += e[:, c]
    return e / total[:, None]


def train(train_x, train_y):
    """Trains the float network with Adam and returns its layers as (weights, bias)."""
    rng = np.random.default_rng(INIT_SEED)
    params = []
    for n_in, n_out in zip(LAYERS[:-1], LAYERS[1:]):
        w = fix(rng.normal(0.0, np.sqrt(2.0 / n_in), (n_out, n_in)), WEIGHT_BITS)
        params.append([w, np.zeros(n_out)])

    m = [[np.zeros_like(p) for p in layer] for layer in params]
    v = [[np.zeros_like(p) for p in layer] for layer in params]
    beta1, beta2, power1, power2 = 0.9, 0.999, 1.0, 1.0
    onehot = np.eye(CLASSES)[train_y]

    for epoch in range(EPOCHS):
        order = rng.permutation(len(train_y))
        for first in range(0, len(order) - BATCH + 1, BATCH):
            batch = order[first:first + BATCH]
            outputs = float_forward(params, train_x[batch])

            # The gradient of the mean cross entropy, back through each layer
            delta = fix((softmax(outputs[-1]) - onehot[batch]) / BATCH, DELTA_BITS)
            grads = [None] * len(params)
            for k in range(len(params) - 1, -1, -1):
                grads[k] = [delta.T @ outputs[k], delta.sum(axis=0)]
                if k > 0:
                    delta = fix((delta @ params[k][0]) * (outputs[k] > 0), DELTA_BITS)

            power1 *= beta1
            power2 *= beta2
            for k in range(len(params)):
                for i in range(2):
                    g = grads[k][i]
                    m[k][i] = beta1 * m[k][i] + (1 - beta1) * g
                    v[k][i] = beta2 * v[k][i] + (1 - beta2) * g * g
                    step = RATE * (m[k][i] / (1 - power1)) / (np.sqrt(v[k][i] / (1 - power2)) + 1e-8)
                    params[k][i] = fix(params[k][i] - step, WEIGHT_BITS)

    return params


"""Int8 Network"""


def requantize(acc, mult, shift):
    """Returns sat(round(acc * mult / 2^shift)), rounded half away from zero, as nn.h does."""
    p = acc.astype(np.int64) * mult
    if shift > 0:
        half = np.int64(1) << (shift - 1)
        p = np.where(p >= 0, (p + half) >> shift, -((-p + half) >> shift))
    return np.clip(p, -128, 127)


def scale_to_mult(scale):
    """Returns the multiplier of 31 bits and the shift of 0 to 31 nearest to scale."""
    shift = 31
    while shift > 0 and round(scale * (1 << shift)) >= 1 << 31:
        shift -= 1
    return int(round(scale * (1 << shift))), shift


def quantize(params, train_q):
    """Returns the int8 layers as (weights, bias, mult, shift), with scales set on the training pictures."""
    layers = []
    in_scale = 1.0 / (1 << INPUT_BITS) # the float value of one step of a layer's input
    x = train_q
    for k, (w, b) in enumerate(params):
        w_scale = np.abs(w).max() / 127
        wq = np.clip(np.round(w / w_scale), -127, 127).astype(np.int64)
        bq = np.round(b / (in_scale * w_scale)).astype(np.int64)
        acc = x @ wq.T + bq

        # The largest sum seen becomes 127: of a hidden layer the largest positive, as ReLU drops the rest
        last = k == len(params) - 1
        top = np.abs(acc).max() if last else acc.max()
        mult, shift = scale_to_mult(127 / top)
        layers.append((wq, bq, mult, shift))

        x = requantize(acc, mult, shift)
        if not last:
            x = np.maximum(x, 0)
        in_scale = in_scale * w_scale * (1 << shift) / mult

    return layers


def int8_forward(layers, x):
    """Returns the int8 outputs of the last layer for pictures x."""
    for k, (wq, bq, mult, shift) in enumerate(layers):
        x = requantize(x @ wq.T + bq, mult, shift)
        if k < len(layers) - 1:
            x = np.maximum(x, 0)
    return x


"""Convolutional Network"""


def windows(x):
    """Returns the CONV_K by CONV_K windows of pictures x, stride 1, each row by row, as nn_conv reads them."""
    p = x.reshape(-1, SIDE, SIDE)
    parts = [p[:, i:i + CONV_OUT, j:j + CONV_OUT] for i in range(CONV_K) for j in range(CONV_K)]
    return np.stack(parts, axis=-1).reshape(len(x), CONV_OUT * CONV_OUT, CONV_K * CONV_K)


def pool(z):
    """Returns the largest value of each CONV_POOL by CONV_POOL window of z, picture by place by channel."""
    z = z.reshape(-1, CONV_POOLED, CONV_POOL, CONV_POOLED, CONV_POOL, CONV_CHANNELS)
    return z.max(axis=(2, 4))


def flatten(pooled):
    """Returns the pooled channels as the dense layer reads them: channel, row, column."""
    return pooled.transpose(0, 3, 1, 2).reshape(len(pooled), CONV_FEATURES)


def conv_float_forward(params, x):
    """Returns the windows, the convolution after ReLU, the pooled values and the outputs for inputs x."""
    (wc, bc), (wd, bd) = params
    win = windows(x)
    z = fix(np.maximum(win @ wc.T + bc, 0.0), HIDDEN_BITS)
    pooled = pool(z)
    out = flatten(pooled) @ wd.T + bd
    return win, z, pooled, out


def conv_train(train_x, train_y):
    """Trains the float convolutional network with Adam, as train does, and returns its two layers."""
    rng = np.random.default_rng(INIT_SEED)
    n_window = CONV_K * CONV_K
    params = [
        [fix(rng.normal(0.0, np.sqrt(2.0 / n_window), (CONV_CHANNELS, n_window)), WEIGHT_BITS),
         np.zeros(CONV_CHANNELS)],
        [fix(rng.normal(0.0, np.sqrt(2.0 / CONV_FEATURES), (CLASSES, CONV_FEATURES)), WEIGHT_BITS),
         np.zeros(CLASSES)],
    ]

    m = [[np.zeros_like(p) for p in layer] for layer in params]
    v = [[np.zeros_like(p) for p in layer] for layer in params]
    beta1, beta2, power1, power2 = 0.9, 0.999, 1.0, 1.0
    onehot = np.eye(CLASSES)[train_y]

    for epoch in range(EPOCHS):
        order = rng.permutation(len(train_y))
        for first in range(0, len(order) - BATCH + 1, BATCH):
            batch = order[first:first + BATCH]
            win, z, pooled, out = conv_float_forward(params, train_x[batch])

            # The dense layer
            delta = fix((softmax(out) - onehot[batch]) / BATCH, DELTA_BITS)
            grads = [None, [delta.T @ flatten(pooled), delta.sum(axis=0)]]

            # Back through the pooling to the first largest value of each window in the order of its
            # rows and columns, the trainer's own rule for equal values, since nn_maxpool gives only
            # the value; then through ReLU
            back = fix(delta @ params[1][0], DELTA_BITS)
            back = back.reshape(BATCH, CONV_CHANNELS, CONV_POOLED, CONV_POOLED).transpose(0, 2, 3, 1)
            shaped = z.reshape(BATCH, CONV_POOLED, CONV_POOL, CONV_POOLED, CONV_POOL, CONV_CHANNELS)
            cells = shaped.transpose(0, 1, 3, 5, 2, 4).reshape(BATCH, CONV_POOLED, CONV_POOLED, CONV_CHANNELS, -1)
            first = np.arange(CONV_POOL * CONV_POOL) == cells.argmax(axis=-1)[..., None]
            top = first.reshape(cells.shape[:4] + (CONV_POOL, CONV_POOL)).transpose(0, 1, 4, 2, 5, 3)
            back = (top * back[:, :, None, :, None, :]).reshape(z.shape) * (z > 0)

            # The convolution
            grads[0] = [back.reshape(-1, CONV_CHANNELS).T @ win.reshape(-1, n_window), back.sum(axis=(0, 1))]

            power1 *= beta1
            power2 *= beta2
            for k in range(len(params)):
                for i in range(2):
                    g = grads[k][i]
                    m[k][i] = beta1 * m[k][i] + (1 - beta1) * g
                    v[k][i] = beta2 * v[k][i] + (1 - beta2) * g * g
                    step = RATE * (m[k][i] / (1 - power1)) / (np.sqrt(v[k][i] / (1 - power2)) + 1e-8)
                    params[k][i] = fix(params[k][i] - step, WEIGHT_BITS)

    return params


def conv_int8_sums(wq, bq, x):
    """Returns the int32 sums of the int8 convolution for pictures x, picture by place by channel."""
    return windows(x) @ wq.T + bq


def conv_int8_features(conv, x):
    """Returns the inputs of the dense layer of the int8 model: the convolution, ReLU and pooling."""
    wq, bq, mult, shift = conv
    features = np.zeros((len(x), CONV_FEATURES), dtype=np.int64)
    for first in range(0, len(x), 1000):
        part = slice(first, min(first + 1000, len(x)))
        z = np.maximum(requantize(conv_int8_sums(wq, bq, x[part]), mult, shift), 0)
        features[part] = flatten(pool(z))
    return features


def conv_quantize(params, train_q):
    """Returns the two int8 layers as (weights, bias, mult, shift), as quantize does."""
    (wc, bc), (wd, bd) = params

    # The convolution: its largest sum seen becomes 127
    in_scale = 1.0 / (1 << INPUT_BITS)
    w_scale = np.abs(wc).max() / 127
    wq = np.clip(np.round(wc / w_scale), -127, 127).astype(np.int64)
    bq = np.round(bc / (in_scale * w_scale)).astype(np.int64)
    top = max(conv_int8_sums(wq, bq, train_q[first:first + 1000]).max()
              for first in range(0, len(train_q), 1000))
    mult, shift = scale_to_mult(127 / top)
    conv = (wq, bq, mult, shift)

    # The dense layer, on the pooled outputs: its largest magnitude becomes 127
    x = conv_int8_features(conv, train_q)
    in_scale = in_scale * w_scale * (1 << shift) / mult
    w_scale = np.abs(wd).max() / 127
    wq = np.clip(np.round(wd / w_scale), -127, 127).astype(np.int64)
    bq = np.round(bd / (in_scale * w_scale)).astype(np.int64)
    mult, shift = scale_to_mult(127 / np.abs(x @ wq.T + bq).max())

    return [conv, (wq, bq, mult, shift)]


def conv_int8_forward(layers, x):
    """Returns the int8 outputs of the convolutional model for pictures x."""
    wq, bq, mult, shift = layers[1]
    return requantize(conv_int8_features(layers[0], x) @ wq.T + bq, mult, shift)


"""Files"""


def c_rows(values, width, form="%4d,"):
    """Returns the values as lines of C, width values to a line."""
    lines = []
    for first in range(0, len(values), width):
        lines.append("    " + " ".join(form % v for v in values[first:first + width]))
    return lines


def weights_h(layers):
    """Returns the text of weights.h."""
    out = [
        "// The int8 model of the digit recognizer, written by model/train.py: do not edit",
        "",
        "#ifndef DIGITS_WEIGHTS_H",
        "#define DIGITS_WEIGHTS_H",
        "",
        "#include <stdint.h>",
        "",
        "#define DIGITS_SIDE     %-10d // a picture is DIGITS_SIDE by DIGITS_SIDE bytes, 0 to 127" % SIDE,
        "#define DIGITS_INPUTS   %-10d // the bytes of a picture, row by row" % LAYERS[0],
        "#define DIGITS_HIDDEN1  %-10d // the outputs of layer 1" % LAYERS[1],
        "#define DIGITS_HIDDEN2  %-10d // the outputs of layer 2" % LAYERS[2],
        "#define DIGITS_CLASSES  %-10d // the outputs of layer 3, one for each digit" % LAYERS[3],
        "#define DIGITS_TESTS    %-10d // the test pictures" % TEST_COUNT,
        "",
        "// The scale of each layer: the sum times MULT, shifted right by SHIFT",
    ]
    for k, (wq, bq, mult, shift) in enumerate(layers):
        out.append("#define DIGITS_L%d_MULT   %d" % (k + 1, mult))
        out.append("#define DIGITS_L%d_SHIFT  %d" % (k + 1, shift))
    out.append("")
    out.append("// The weights of a layer, a row of its inputs for each output, then its biases")
    for k, (wq, bq, mult, shift) in enumerate(layers):
        out.append("extern const int8_t digits_l%d_weights[%d * %d];" % (k + 1, wq.shape[0], wq.shape[1]))
        out.append("extern const int32_t digits_l%d_bias[%d];" % (k + 1, wq.shape[0]))
    out += [
        "",
        "// The test pictures and their digits",
        "extern const int8_t digits_tests[DIGITS_TESTS][DIGITS_INPUTS];",
        "extern const uint8_t digits_test_labels[DIGITS_TESTS];",
        "",
        "#endif",
    ]
    return "\n".join(out) + "\n"


def weights_c(layers, test_q, test_y):
    """Returns the text of weights.c; each tensor starts at a multiple of 4, as nn.h asks."""
    out = [
        "// The int8 model of the digit recognizer, written by model/train.py: do not edit",
        "",
        "#include \"weights.h\"",
    ]
    for k, (wq, bq, mult, shift) in enumerate(layers):
        out += ["", "_Alignas(4) const int8_t digits_l%d_weights[%d * %d] = {" % (k + 1, wq.shape[0], wq.shape[1])]
        for row in wq:
            out += c_rows(row, 16)
        out += ["};", "", "const int32_t digits_l%d_bias[%d] = {" % (k + 1, wq.shape[0])]
        out += c_rows(bq, 8, "%7d,")
        out += ["};"]

    out += ["", "_Alignas(4) const int8_t digits_tests[DIGITS_TESTS][DIGITS_INPUTS] = {"]
    for n, picture in enumerate(test_q):
        out.append("    // %d: digit %d" % (n, test_y[n]))
        out.append("    {")
        out += ["    " + line for line in c_rows(picture, SIDE)]
        out.append("    },")
    out += ["};", "", "const uint8_t digits_test_labels[DIGITS_TESTS] = {"]
    out += c_rows(test_y, 10)
    out += ["};"]
    return "\n".join(out) + "\n"


def conv_weights_h(layers):
    """Returns the text of conv_weights.h."""
    out = [
        "// The int8 model of the convolutional digit recognizer, written by",
        "// model/train.py --conv: do not edit",
        "",
        "#ifndef CONV_WEIGHTS_H",
        "#define CONV_WEIGHTS_H",
        "",
        "#include <stdint.h>",
        "",
        "#define CONV_K          %-10d // a window of the convolution is CONV_K by CONV_K" % CONV_K,
        "#define CONV_CHANNELS   %-10d // the channels of the convolution's output" % CONV_CHANNELS,
        "#define CONV_OUT        %-10d // a channel of it is CONV_OUT by CONV_OUT" % CONV_OUT,
        "#define CONV_POOL       %-10d // a window of max pooling is CONV_POOL by CONV_POOL" % CONV_POOL,
        "#define CONV_POOLED     %-10d // a channel after pooling is CONV_POOLED by CONV_POOLED" % CONV_POOLED,
        "#define CONV_FEATURES   %-10d // the inputs of the dense layer, channel by channel" % CONV_FEATURES,
        "#define CONV_CLASSES    %-10d // the outputs of the dense layer, one for each digit" % CLASSES,
        "",
        "// The scale of each layer: the sum times MULT, shifted right by SHIFT",
    ]
    for k, (wq, bq, mult, shift) in enumerate(layers):
        out.append("#define CONV_L%d_MULT     %d" % (k + 1, mult))
        out.append("#define CONV_L%d_SHIFT    %d" % (k + 1, shift))
    out += [
        "",
        "// Layer 1, the convolution: a row of CONV_K * CONV_K weights for each",
        "// channel, row by row, padded with zeros to a multiple of 4 as nn.h asks;",
        "// layer 2, the dense layer: a row of CONV_FEATURES for each digit",
    ]
    for k, (wq, bq, mult, shift) in enumerate(layers):
        out.append("extern const int8_t conv_l%d_weights[%d * %d];" % (k + 1, wq.shape[0], -(-wq.shape[1] // 4) * 4))
        out.append("extern const int32_t conv_l%d_bias[%d];" % (k + 1, wq.shape[0]))
    out += ["", "#endif"]
    return "\n".join(out) + "\n"


def conv_weights_c(layers):
    """Returns the text of conv_weights.c; each tensor starts at a multiple of 4."""
    out = [
        "// The int8 model of the convolutional digit recognizer, written by",
        "// model/train.py --conv: do not edit",
        "",
        "#include \"conv_weights.h\"",
    ]
    for k, (wq, bq, mult, shift) in enumerate(layers):
        width = -(-wq.shape[1] // 4) * 4
        out += ["", "_Alignas(4) const int8_t conv_l%d_weights[%d * %d] = {" % (k + 1, wq.shape[0], width)]
        for row in wq:
            out += c_rows(np.concatenate([row, np.zeros(width - len(row), dtype=np.int64)]), min(width, 16))
        out += ["};", "", "const int32_t conv_l%d_bias[%d] = {" % (k + 1, wq.shape[0])]
        out += c_rows(bq, 8, "%7d,")
        out += ["};"]
    return "\n".join(out) + "\n"


def expected_txt(answers, test_y):
    """Returns the output of digits: one line a picture, then the count right."""
    out = ["picture %d: digit %d, read %d" % (n, test_y[n], answers[n]) for n in range(len(test_y))]
    out.append("right: %d of %d" % ((answers == test_y).sum(), len(test_y)))
    return "\n".join(out) + "\n"


def main():
    args = sys.argv[1:]
    conv = "--conv" in args
    check = "--check" in args
    if len(args) != conv + check:
        print("Usage: python3 -I train.py [--conv] [--check]", file=sys.stderr)
        sys.exit(2)

    glyphs = load_digits()
    train_q, train_y = make_pictures(glyphs, TRAIN_SEED, TRAIN_COUNT)
    held_q, held_y = make_pictures(glyphs, HELD_SEED, HELD_COUNT)
    test_q, test_y = make_pictures(glyphs, TEST_SEED, TEST_COUNT)

    if conv:
        params = conv_train(train_q / (1 << INPUT_BITS), train_y)
        float_answers = conv_float_forward(params, held_q / (1 << INPUT_BITS))[-1].argmax(axis=1)
        layers = conv_quantize(params, train_q)
        int8_answers = conv_int8_forward(layers, held_q).argmax(axis=1)
        test_answers = conv_int8_forward(layers, test_q).argmax(axis=1)
        needed = CONV_ACCURACY_NEEDED
    else:
        params = train(train_q / (1 << INPUT_BITS), train_y)
        float_answers = float_forward(params, held_q / (1 << INPUT_BITS))[-1].argmax(axis=1)
        layers = quantize(params, train_q)
        int8_answers = int8_forward(layers, held_q).argmax(axis=1)
        test_answers = int8_forward(layers, test_q).argmax(axis=1)
        needed = ACCURACY_NEEDED
    float_right = (float_answers == held_y).mean()
    int8_right = (int8_answers == held_y).mean()

    print("float accuracy: %.2f %% of %d held-out pictures" % (100 * float_right, HELD_COUNT))
    print("int8 accuracy: %.2f %% of %d held-out pictures" % (100 * int8_right, HELD_COUNT))

    if conv:
        files = {
            "conv_weights.h": conv_weights_h(layers),
            "conv_weights.c": conv_weights_c(layers),
            "conv_expected.txt": expected_txt(test_answers, test_y),
        }
    else:
        files = {
            "weights.h": weights_h(layers),
            "weights.c": weights_c(layers, test_q, test_y),
            "expected.txt": expected_txt(test_answers, test_y),
        }

    failed = int8_right < needed
    if failed:
        print("Invalid model: the int8 accuracy is below %d %%" % (100 * needed))

    for name, text in files.items():
        path = os.path.join(HERE, name)
        if check:
            try:
                with open(path) as f:
                    same = f.read() == text
            except OSError:
                same = False
            print("%s: %s" % (name, "same" if same else "differs"))
            failed = failed or not same
        else:
            with open(path, "w") as f:
                f.write(text)
            print("wrote %s" % name)

    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
