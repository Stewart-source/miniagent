CC      = gcc
CFLAGS  = -Wall -Wextra -g -Iinclude -D_GNU_SOURCE -D_XOPEN_SOURCE_EXTENDED
LDFLAGS = -lncursesw

SRC    = $(wildcard src/*.c)
OBJ    = $(SRC:src/%.c=build/%.o)
TARGET = mini-agent

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) -o $(TARGET) $(LDFLAGS)

build/%.o: src/%.c
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build $(TARGET)

.PHONY: all clean
