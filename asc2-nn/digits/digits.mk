# The digit recognizer, included by the Makefile of asc2-nn.
#
#   make digits       digits in both forms for the machine, and for this
#                     computer
#   make digits-check runs them, as digits/check.sh says
#   make digits-conv  digits_conv, the convolutional recognizer, in the
#                     same three forms
#   make digits-conv-check
#                       runs them
#
# The models are model/weights.c and model/conv_weights.c, which
# model/train.py writes and which are checked in, so the build needs no
# Python. digits_conv reads the test pictures of model/weights.c.

DIGITS_CFLAGS=$(NN_CFLAGS) -Imodel
DIGITS_HOST_CFLAGS=$(HOST_CFLAGS) -Imodel
DIGITS_OBJS=$(BUILD_DIR)/digits/digits.o $(BUILD_DIR)/digits/weights.o

DIGITS_CONV_OBJS=$(BUILD_DIR)/digits/digits_conv.o \
                 $(BUILD_DIR)/digits/conv_weights.o $(BUILD_DIR)/digits/weights.o

DIGITS=$(BUILD_DIR)/plain/digits.bin $(BUILD_DIR)/array/digits.bin \
       $(BUILD_DIR)/host/digits
DIGITS_CONV=$(BUILD_DIR)/plain/digits_conv.bin $(BUILD_DIR)/array/digits_conv.bin \
            $(BUILD_DIR)/host/digits_conv

.PHONY: digits digits-conv
digits: $(DIGITS)
digits-conv: $(DIGITS_CONV)

all: digits digits-conv

.PHONY: digits-check digits-conv-check
digits-check: digits
	sh digits/check.sh

digits-conv-check: digits-conv
	sh digits/check.sh digits_conv model/conv_expected.txt

# The program and the model are the same in both forms; only the layers differ
$(BUILD_DIR)/digits/digits.o: digits/digits.c model/weights.h nn.h $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(DIGITS_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/digits/weights.o: model/weights.c model/weights.h $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(DIGITS_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/plain/digits.elf: $(DIGITS_OBJS) $(NN_PLAIN_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $(DIGITS_OBJS) $(NN_PLAIN_OBJS) $(NN_END)

$(BUILD_DIR)/array/digits.elf: $(DIGITS_OBJS) $(NN_ARRAY_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $(DIGITS_OBJS) $(NN_ARRAY_OBJS) $(NN_END)

$(BUILD_DIR)/host/digits: digits/digits.c model/weights.c model/weights.h nn.h $(NN_HOST_OBJS) $(NN_HOST_END)
	$(HOST_CC) $(DIGITS_HOST_CFLAGS) -o $@ digits/digits.c model/weights.c $(NN_HOST_OBJS) $(NN_HOST_END)

$(BUILD_DIR)/digits/digits_conv.o: digits/digits_conv.c model/weights.h model/conv_weights.h nn.h $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(DIGITS_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/digits/conv_weights.o: model/conv_weights.c model/conv_weights.h $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(DIGITS_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/plain/digits_conv.elf: $(DIGITS_CONV_OBJS) $(NN_PLAIN_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $(DIGITS_CONV_OBJS) $(NN_PLAIN_OBJS) $(NN_END)

$(BUILD_DIR)/array/digits_conv.elf: $(DIGITS_CONV_OBJS) $(NN_ARRAY_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $(DIGITS_CONV_OBJS) $(NN_ARRAY_OBJS) $(NN_END)

$(BUILD_DIR)/host/digits_conv: digits/digits_conv.c model/weights.c model/weights.h model/conv_weights.c model/conv_weights.h nn.h $(NN_HOST_OBJS) $(NN_HOST_END)
	$(HOST_CC) $(DIGITS_HOST_CFLAGS) -o $@ digits/digits_conv.c model/conv_weights.c model/weights.c $(NN_HOST_OBJS) $(NN_HOST_END)
