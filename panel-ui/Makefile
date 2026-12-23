CROSS ?= aarch64-linux-musl-
CC = $(CROSS)gcc
LVGL_DIR ?= lvgl-9.2.2
CFLAGS = -O1 -pthread -DLV_CONF_INCLUDE_SIMPLE -I. -I$(LVGL_DIR)
LVGL_SRCS = $(shell find $(LVGL_DIR)/src -name '*.c')
OBJS = build/main.o $(patsubst $(LVGL_DIR)/%.c,build/lvgl/%.o,$(LVGL_SRCS))

all: build/lvgl_hello

build/main.o: main.c lv_conf.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/lvgl/%.o: $(LVGL_DIR)/%.c lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/lvgl_hello: $(OBJS)
	$(CC) -static -pthread -o $@ $(OBJS) -lm

clean:
	rm -rf build

.PHONY: all clean
