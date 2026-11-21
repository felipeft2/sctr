CC=gcc
CFLAGS=-g -Wall -Wextra -D_GNU_SOURCE
INCLUDES = -I. \
    -I./data_structures/include/ \
    -I./threads/include/ \
    -I./utils/include/ \
    -I./cjson/
    # -I./microui/include 

DEFINES=-DSTB_DS_IMPLEMENTATION
LIBS=-lpthread -lm # -lSDL2main -lSDL2 -lGL

SDL=$(shell sdl2-config --cflags --libs)

WARNING=-Wall -W

# CFLAGS += $(shell pkg-config --cflags json-c)
# LDFLAGS += $(shell pkg-config --libs json-c)

# $(wildcard microui/source/*.c) 
SRC := main.c \
       cjson/cJSON.c \
       $(wildcard threads/source/*.c) \
       $(wildcard utils/source/*.c) \
       $(wildcard data_structures/source/*.c)
SRC_DEBUG := main.c \
       $(wildcard threads/source/*.c) \
       $(wildcard utils/source/*.c) \
       data_structures/concurrent_queue.c
BUILD_DIR=./binaries
TARGET=$(BUILD_DIR)/main.exe

.PHONY: all compile run clean

all: compile

# clang-tidy main.c -- -lpcap
# clang-tidy spoof.c -- -lpcap

compile:
	mkdir -p $(BUILD_DIR)
	$(CC) $(SRC) $(INCLUDES) $(CFLAGS) $(SDL) $(LDFLAGS) $(DEFINES) $(WARNING) $(LIBS) -o $(TARGET)

run: compile
	sudo $(TARGET)

test:
	@for c in $(SRC_DEBUG); do \
		echo "Checking $$c..."; \
		clang-tidy $$c -- -std=c11 $(CFLAGS) $(INCLUDES) $(DEFINES) $(SDL); \
	done