# Host unit tests (runs on a PC, no board needed):  make -C test
CC      ?= cc
SRC_DIR := ../firmware/WheelSpeedBoard/Core
CFLAGS  := -std=c11 -O1 -g -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror \
           -fsanitize=address,undefined -fno-omit-frame-pointer -I$(SRC_DIR)/Inc
SRCS    := test_main.c $(SRC_DIR)/Src/wheel_speed.c $(SRC_DIR)/Src/can_msgs.c

run: build/test_runner
	./build/test_runner

build/test_runner: $(SRCS) $(SRC_DIR)/Inc/wheel_speed.h $(SRC_DIR)/Inc/can_msgs.h Makefile
	@mkdir -p build
	$(CC) $(CFLAGS) $(SRCS) -o $@

clean:
	rm -rf build

.PHONY: run clean
