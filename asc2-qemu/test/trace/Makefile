# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds the pipe trace comparer used by ../trace.sh.

FOLDER_VARIABLES=BUILD
include ../../../folders.mk

CC=gcc
CFLAGS=-g -O2 -std=c11 -Wall -Wextra -Werror

BUILD=../../build/trace

.PHONY: all
all: $(BUILD)/compare

$(BUILD)/compare: compare.c
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ compare.c

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
