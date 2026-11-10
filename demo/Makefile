CC=gcc

SRC=main.c
SRC+=../microui/microui.c
SRC+=renderer.c

# ./SDL3-3.4.10/x86_64-w64-mingw32
SDL=$(sdl2-config --cflags --libs)# ../SDL2-2.32.2/x86_64-w64-mingw32

INCLUDES=-I$(SDL)/include
INCLUDES+=-I../microui

LIBS=-L$(SDL)/lib 
LIBS+=-lSDL2main -lSDL2 -lGL # -lopengl32 # lmingw32

BINARIES=../binaries
OUTPUT=$(BINARIES)/main.exe

CFLAGS=-g -Wall -Wextra

.PHONY: all compile run clean

all: compile

run: compile
	./$(OUTPUT)

compile: 
	mkdir -p $(BINARIES)
	$(CC) $(SRC) $(CFLAGS) $(INCLUDES) $(LIBS) -o $(OUTPUT)

clean:
	rm -f $(OUTPUT)

# sanity: 
# 	if [ ! -d  || ! -d || ! -d]; then
# 
# 	fi;