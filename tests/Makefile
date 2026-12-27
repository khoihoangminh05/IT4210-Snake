# PC tools (no STM32 board needed)
#   make -C tests          -> build and run the engine unit tests
#   make -C tests screens  -> render every screen of the real UI code to PPM
#                             files in tests/screens/ (PC simulator)
CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -I../App/Inc
SRC      = ../App/Src/snake_engine.c
UI_SRC   = ../App/Src/app_core.c ../App/Src/ui.c ../App/Src/gfx.c ../App/Src/theme.c \
           ../App/Src/snake_engine.c $(wildcard ../Utilities/Fonts/font*.c)

all: run

test_snake_engine: test_snake_engine.c $(SRC)
	$(CC) $(CFLAGS) -o $@ $^

run: test_snake_engine
	./test_snake_engine

render_screens: render_screens.c $(UI_SRC)
	$(CC) -std=c11 -O2 -Wall -Wextra -I../App/Inc -I../Utilities/Fonts -o $@ $^

screens: render_screens
	mkdir -p screens
	./render_screens screens

clean:
	rm -rf test_snake_engine render_screens screens *.ppm

.PHONY: all run screens clean
