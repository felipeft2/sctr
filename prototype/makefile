CC=gcc
CFLAGS=-g -Wall -Wextra -I. -I./data_structures -I./threads -I./cjson/cJSON.h

DEFINES=-DSTB_DS_IMPLEMENTATION
LIBS=-lpcap -lpthread -lm 

WARNING=-Wall -W

CFLAGS += $(shell pkg-config --cflags json-c)
LDFLAGS += $(shell pkg-config --libs json-c)

SRC=main.c
BUILD_DIR=./binaries
C_FILES=./cjson/cJSON.c
TARGET=$(BUILD_DIR)/main.exe

.PHONY: all compile run clean

all: compile

# clang-tidy main.c -- -lpcap
# clang-tidy spoof.c -- -lpcap

compile:
	$(CC) $(SRC) $(CFLAGS) $(LDFLAGS) $(DEFINES) $(WARNING) $(LIBS) -o $(TARGET)

run: compile
	sudo $(TARGET)

test:
	for c in $(C_FILES); do \
		clang-tidy $$c -- -std=c11 -I./include -lpcap -lpthread; \
	done