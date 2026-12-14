CC      ?= cc
CFLAGS  ?= -O3 -march=native
# always-on flags live in their own variable so `make CFLAGS=...` can't drop them
WARN    = -std=c11 -Wall -Wextra -Wpedantic -Wshadow -D_POSIX_C_SOURCE=200809L
LDLIBS  ?= -lm -lpthread

SRC  = src/scene.c src/render.c src/image.c
OBJ  = $(SRC:.c=.o)

.PHONY: all test clean demo

all: lumen

lumen: $(OBJ) src/main.o
	$(CC) $(WARN) $(CFLAGS) -o $@ $^ $(LDLIBS)

tests/test_lumen: $(OBJ) tests/test_lumen.o
	$(CC) $(WARN) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c src/*.h
	$(CC) $(WARN) $(CFLAGS) -c -o $@ $<

test: tests/test_lumen
	./tests/test_lumen

demo: lumen
	./lumen -s cornell -w 600 -n 512 -o docs/cornell.png
	./lumen -s spheres -w 960 -n 256 -o docs/spheres.png

clean:
	rm -f lumen tests/test_lumen src/*.o tests/*.o
