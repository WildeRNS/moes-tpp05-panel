CC = /home/hermes/.local/opt/aarch64-linux-musl-cross/bin/aarch64-linux-musl-gcc
CXX = /home/hermes/.local/opt/aarch64-linux-musl-cross/bin/aarch64-linux-musl-g++
CFLAGS = -O1 -pthread -DLV_CONF_INCLUDE_SIMPLE -I. -I lvgl-9.2.2
LVGL_SRCS = $(shell find lvgl-9.2.2/src -name '*.c')
OBJS = build/main.o build/assistant.o $(patsubst lvgl-9.2.2/%.c,build/lvgl/%.o,$(LVGL_SRCS))

# Local wake-word detector (ESPHome micro-wake-word alexa v2 + TFLM)
TFLM_DIR ?= /home/hermes/.hermes/profiles/developer/cache/scratch/tflite-micro
TFLM_LIB ?= $(TFLM_DIR)/gen/linux_aarch64_release_with_logs_gcc/lib/libtensorflow-microlite.a
WAKE_MF_DIR = wake/include/tensorflow/lite/experimental/microfrontend/lib
WAKE_INC = -I wake/include -I wake/kissfft -I$(TFLM_DIR) \
           -I$(TFLM_DIR)/tensorflow/lite/micro/tools/make/downloads/flatbuffers/include \
           -I$(TFLM_DIR)/tensorflow/lite/micro/tools/make/downloads/eyalroz_printf/src
WAKE_MF_C = $(wildcard $(WAKE_MF_DIR)/*.c)
WAKE_MF_CC = $(wildcard $(WAKE_MF_DIR)/*.cc)
WAKE_OBJS = $(patsubst wake/%.c,build/wake/%.o,$(WAKE_MF_C)) \
            $(patsubst wake/%.cc,build/wake/%.o,$(WAKE_MF_CC)) \
            build/wake/kissfft/kiss_fft.o build/wake/kissfft/kiss_fftr.o \
            build/wake/alexa_model_data.o build/wake/wake_local.o

all: build/lvgl_hello

build/main.o: main.c lv_conf.h assistant.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/assistant.o: assistant.c assistant.h wake/wake_local.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/lvgl/%.o: lvgl-9.2.2/%.c lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/wake/%.o: wake/%.c
	@mkdir -p $(dir $@)
	$(CC) -O2 -std=gnu11 $(WAKE_INC) -c $< -o $@

build/wake/%.o: wake/%.cc
	@mkdir -p $(dir $@)
	$(CXX) -O2 -std=c++17 $(WAKE_INC) -c $< -o $@

build/wake/kissfft/%.o: wake/kissfft/%.c
	@mkdir -p $(dir $@)
	$(CC) -O2 -DFIXED_POINT=16 -I wake/kissfft -c $< -o $@

build/wake/alexa_model_data.o: wake/alexa_model_data.c
	@mkdir -p build/wake
	$(CC) -O2 -c $< -o $@

build/wake/wake_local.o: wake/wake_local.cpp wake/wake_local.h
	@mkdir -p build/wake
	$(CXX) -O2 -std=c++17 -fno-exceptions -fno-rtti \
	  -DTFLITE_SINGLE_ROUNDING=1 -DTFLM_REMOVE_VIRTUAL_DELETE \
	  -DFLATBUFFERS_LOCALE_INDEPENDENT=0 -DFLATBUFFERS_PREFER_PRINTF=1 \
	  $(WAKE_INC) -c $< -o $@

build/lvgl_hello: $(OBJS) $(WAKE_OBJS)
	$(CXX) -static -pthread -o $@ $(OBJS) $(WAKE_OBJS) $(TFLM_LIB) -lm

clean:
	rm -rf build
