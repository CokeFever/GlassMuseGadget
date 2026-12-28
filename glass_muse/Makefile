ANDROID_SDK ?= $(HOME)/Library/Android/sdk
NDK ?= $(ANDROID_SDK)/ndk/28.2.13676358
CC := $(NDK)/toolchains/llvm/prebuilt/darwin-x86_64/bin/armv7a-linux-androideabi21-clang

BTSTACK := ../btstack
XPLAT := ../muse-gadget-sdk/xplat
MGLS := $(XPLAT)/mg_link_setup
MGDS := $(XPLAT)/mg_device_session
LC3FX := $(XPLAT)/lc3fx
TH264 := $(XPLAT)/tinyh264
VP8 := $(XPLAT)/libvpx_vp8

INCLUDES := \
	-I. \
	-I$(BTSTACK)/src \
	-I$(BTSTACK)/src/ble \
	-I$(BTSTACK)/platform/posix \
	-I$(BTSTACK)/platform/embedded \
	-I$(BTSTACK)/chipset/bcm \
	-I$(BTSTACK)/3rd-party/micro-ecc \
	-I$(BTSTACK)/3rd-party/rijndael \
	-I$(BTSTACK)/3rd-party/tinydir \
	-I../muse-gadget-sdk/protocols \
	-I$(XPLAT)/include \
	-I$(XPLAT)/libsbc/include \
	-I$(MGLS)/include \
	-I$(MGLS)/src \
	-I$(MGLS)/src/crypto \
	-I$(MGLS)/third_party/micro-ecc \
	-I$(MGDS)/include \
	-I$(LC3FX)/include \
	-I$(LC3FX)/src \
	-I$(TH264)/src \
	-I$(VP8)/src \
	-I$(VP8)/src/vpx \
	-I$(VP8)/src/vp8/common \
	-I$(VP8)/src/vp8/decoder \
	-I$(XPLAT)/../beken/components/mg_cmd/core

CFLAGS := -O2 -Wall -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -std=gnu99 \
	-DMGLS_ENABLE_LOG=1 -DMGLS_RELEASE=1 -DuECC_PLATFORM=uECC_arch_other \
	-DMGSEAL_STREAM=1 -DMGSEAL_EXT_SHA=0 -DMGDS_DATA=1 \
	$(INCLUDES)

BTSTACK_SRCS := \
	$(BTSTACK)/src/ad_parser.c \
	$(BTSTACK)/src/btstack_linked_list.c \
	$(BTSTACK)/src/btstack_ltv_builder.c \
	$(BTSTACK)/src/btstack_memory.c \
	$(BTSTACK)/src/btstack_memory_pool.c \
	$(BTSTACK)/src/btstack_ring_buffer.c \
	$(BTSTACK)/src/btstack_run_loop.c \
	$(BTSTACK)/src/btstack_tlv.c \
	$(BTSTACK)/src/btstack_util.c \
	$(BTSTACK)/src/btstack_crypto.c \
	$(BTSTACK)/src/hci.c \
	$(BTSTACK)/src/hci_cmd.c \
	$(BTSTACK)/src/hci_dump.c \
	$(BTSTACK)/src/hci_event.c \
	$(BTSTACK)/src/hci_event_builder.c \
	$(BTSTACK)/src/hci_transport_h4.c \
	$(BTSTACK)/src/l2cap.c \
	$(BTSTACK)/src/l2cap_signaling.c \
	$(BTSTACK)/src/ble/att_db.c \
	$(BTSTACK)/src/ble/att_dispatch.c \
	$(BTSTACK)/src/ble/att_server.c \
	$(BTSTACK)/src/ble/sm.c \
	$(BTSTACK)/src/ble/le_device_db_memory.c \
	$(BTSTACK)/platform/posix/btstack_run_loop_posix.c \
	$(BTSTACK)/platform/posix/btstack_uart_posix.c \
	$(BTSTACK)/platform/posix/hci_dump_posix_stdout.c \
	$(BTSTACK)/chipset/bcm/btstack_chipset_bcm.c \
	$(BTSTACK)/3rd-party/rijndael/rijndael.c \
	$(XPLAT)/libsbc/src/sbc.c \
	$(XPLAT)/libsbc/src/bits.c

MGLS_SRCS := \
	$(MGLS)/src/mg_link_setup.c \
	$(MGLS)/src/mg_token_proof.c \
	$(MGLS)/src/mgls_util.c \
	$(MGLS)/src/crypto/mgls_crypto_builtin.c \
	$(MGLS)/src/crypto/mgls_uecc.c

MGDS_SRCS := \
	$(MGDS)/src/mg_device_session.c \
	$(MGDS)/src/mg_session_seal.c \
	../muse-gadget-sdk/beken/components/mg_cmd/core/mgc_wire.c

LC3FX_SRCS := $(wildcard $(LC3FX)/src/*.c)
TH264_SRCS := $(wildcard $(TH264)/src/*.c)
VP8_SRCS := $(shell find $(VP8)/src -name '*.c' | sort)

SRCS := main.c hud_fb.c glass_audio.c glass_video.c \
	$(BTSTACK_SRCS) $(MGLS_SRCS) $(MGDS_SRCS) $(LC3FX_SRCS) $(TH264_SRCS) $(VP8_SRCS)

OBJS := $(patsubst %.c,build/%.o,$(subst ../,__/,$(SRCS)))

.PHONY: all clean

all: glass_muse

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/__/%.o: ../%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

glass_muse: $(OBJS) glass_muse_gatt.h btstack_config.h
	$(CC) -static -o $@ $(OBJS) -lm

clean:
	rm -rf glass_muse build
