TARGET = libutils.a

CC = gcc
CFLAGS = -Wall -Wextra -g -I./src

SRC_DIR = src/utils
OBJ_DIR = obj

SRCS = $(wildcard $(SRC_DIR)/*.c)
OBJS = $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))

all: $(TARGET)

$(TARGET): $(OBJS)
	@echo "Empaquetando la biblioteca $(TARGET)..."
	ar rcs $@ $^
	@echo "¡utils compilado con éxito!"

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | directories
	@echo "Compilando $<..."
	$(CC) $(CFLAGS) -c $< -o $@

directories:
	@mkdir -p $(OBJ_DIR)

clean:
	@echo "Limpiando archivos de utils..."
	rm -rf $(OBJ_DIR) $(TARGET)

.PHONY: all clean directories
