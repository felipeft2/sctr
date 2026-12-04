CC      = gcc
CFLAGS  = -g -Wall -Wextra -std=gnu17 -D_GNU_SOURCE
LDFLAGS =
LIBS    = -lpthread -lm

# make UI=1  -> build with the microui/SDL2 status window
UI ?= 1

INCLUDES = -I. \
    -I./data_structures/include/ \
    -I./threads/include/ \
    -I./utils/include/ \
    -I./cjson/

SRC := main.c \
       cjson/cJSON.c \
       $(wildcard threads/source/*.c) \
       $(wildcard utils/source/*.c) \
       $(wildcard data_structures/source/*.c)

ifeq ($(UI),1)
    SRC      += $(wildcard microui/source/*.c) $(wildcard ui/source/*.c)
    INCLUDES += -I./microui/include/ -I./ui/include/
    CFLAGS   += -DSCTR_UI $(shell sdl2-config --cflags)
    LIBS     += $(shell sdl2-config --libs) -lGL
endif

# Our own sources only (no vendored cJSON/microui) for clang-tidy.
LINT_SRC := main.c \
       $(wildcard threads/source/*.c) \
       $(wildcard utils/source/*.c) \
       $(wildcard data_structures/source/*.c)

BUILD_DIR = ./binaries
TARGET    = $(BUILD_DIR)/main.exe

.PHONY: all compile run test tsan asan clean

all: compile

compile:
	mkdir -p $(BUILD_DIR)
	$(CC) $(SRC) $(INCLUDES) $(CFLAGS) $(LDFLAGS) $(LIBS) -o $(TARGET)

# No sudo: ports 5000/8080 are unprivileged and broadcast needs no root.
run: compile
	$(TARGET) 2> ./text/err.txt

# Sanitizer builds. Run them the same way as `run` and read text/err.txt.
tsan: CFLAGS += -O1 -fsanitize=thread
tsan: LDFLAGS += -fsanitize=thread
tsan: compile

asan: CFLAGS += -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
asan: LDFLAGS += -fsanitize=address,undefined
asan: compile

test:
	@for c in $(LINT_SRC); do \
		echo "Checking $$c..."; \
		clang-tidy $$c -- $(CFLAGS) $(INCLUDES); \
	done

clean:
	rm -f $(TARGET)
