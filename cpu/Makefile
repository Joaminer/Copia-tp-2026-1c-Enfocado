TARGET = bin/cpu
CC = gcc
CFLAGS = -Wall -Wextra -g -I./include -I../utils/src
LDFLAGS = -L../utils -lutils -lcommons -lpthread

SRCS = $(shell find src -name "*.c")

OBJS = $(patsubst src/%.c, obj/%.o, $(SRCS))

all: directories $(TARGET)

$(TARGET): $(OBJS)
	@echo "Linkeando $(TARGET)..."
	$(CC) -o $@ $^ $(LDFLAGS)
	@echo "¡CPU compilada con éxito!"

obj/%.o: src/%.c
	@mkdir -p obj
	@echo "Compilando $<..."
	$(CC) $(CFLAGS) -c $< -o $@

directories:
	@mkdir -p bin

clean:
	@echo "Limpiando CPU..."
	rm -rf bin obj

release: CFLAGS = -Wall -Wextra -O3 -I./include -I../utils/src
release: directories $(TARGET)

.PHONY: all clean directories
