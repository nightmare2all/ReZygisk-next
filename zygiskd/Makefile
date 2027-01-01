ROOT_DIR := ..
include ../common.mk

BUILD_DIR ?= $(ROOT_DIR)/build

OBJ_ROOT = $(BUILD_DIR)/obj/$(BUILD_TYPE)/zygiskd
OBJ_DIR = $(OBJ_ROOT)/$(ARCH)
CONFIG_STAMP = $(OBJ_ROOT)/build-config.stamp

ZKSU_VERSION ?= $(VER_NAME)

ifeq ($(BUILD_TYPE),release)
	TYPE_CFLAGS = -O3 -ffast-math -flto
	TYPE_LDFLAGS = -Wl,--strip-all -flto
else
	TYPE_CFLAGS = -g -O0 -DDEBUG
	TYPE_LDFLAGS =
endif

ZYGISKD_CFLAGS = -D_GNU_SOURCE -std=c99 -Wpedantic -Wall -Wextra -Werror  \
			 	 -Wformat -Wuninitialized -Wshadow -Wno-zero-length-array \
			 	 -Wno-fixed-enum-extension -Wno-unknown-warning-option    \
				 -Wno-c23-extensions -Wconversion                         \
				 -DMIN_APATCH_VERSION=$(MIN_APATCH_VERSION)               \
				 -DMIN_KSU_VERSION=$(MIN_KSU_VERSION)                     \
				 -DMIN_MAGISK_VERSION=$(MIN_MAGISK_VERSION)               \
				 '-DZKSU_VERSION="$(ZKSU_VERSION)"'                       \
				 $(CUSTOM_HIDING_CFLAGS)

SRCS = src/root_impl/apatch.c src/root_impl/common.c        \
	   src/root_impl/kernelsu.c src/root_impl/magisk.c      \
	   src/companion.c src/crash_guard.c src/custom_hiding.c \
	   src/ksu_uapi.c src/main.c src/utils.c src/zygiskd.c

OBJS = $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(SRCS))
BIN = $(OBJ_DIR)/zygiskd
INCLUDES = -Isrc -Isrc/root_impl

.PHONY: all arch clean
.DEFAULT_GOAL := all

$(CONFIG_STAMP): FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(BUILD_CONFIG_SIGNATURE)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

all:
	@set -e; \
	for arch in $(ARCHS); do                                                                                  \
		$(MAKE) BUILD_TYPE=$(BUILD_TYPE) BUILD_DIR=$(BUILD_DIR) ARCH=$$arch ZKSU_VERSION=$(ZKSU_VERSION) arch; \
	done

	@mkdir -p $(OBJ_ROOT)
	@touch $(OBJ_ROOT)/.done

arch: $(BIN)

clean:
	rm -rf $(BUILD_DIR)/obj/$(BUILD_TYPE)/zygiskd

$(OBJ_DIR)/%.o: src/%.c $(CONFIG_STAMP) Makefile $(ROOT_DIR)/common.mk
	@mkdir -p $(dir $@)
	$(CC_ARCH) $(ZYGISKD_CFLAGS) $(TYPE_CFLAGS) $(INCLUDES) -MMD -MP -MF $@.d -c $< -o $@

$(BIN): $(OBJS) $(CONFIG_STAMP) Makefile $(ROOT_DIR)/common.mk
	@mkdir -p $(dir $@)
	$(CC_ARCH) $(TYPE_LDFLAGS) $(OBJS) -llog -o $@

-include $(OBJS:.o=.d)
