################################################################################

outname = bin/$(1)

define compile_out
	$(CC) $(CFLAGS) -o "$@" $^ $(IDIRS:%=-I%) $(LIBDIRS:%=-L%) $(RUNDIRS:%=-Wl,-rpath,%) $(LIBS:%=-l%)
endef

define compile_objs
	$(CC) $(CFLAGS) -c -o "$@" $< $(IDIRS:%=-I%)
endef

################################################################################

NAME=$(shell pwd | xargs -I{} basename "{}")
CC=gcc
AR=ar
ARFLAGS=rcs
MAKE=make --no-print-directory
STATIC_LIBPATHS = ../utils

SRCS_C += $(shell find src -iname "*.c")
SRCS_H += $(shell find src -iname "*.h")

# 🔹 Dependencias (ajustado para utils estática)
DEPS = $(foreach STL,$(STATIC_LIBPATHS),$(STL)/lib$(notdir $(STL)).a)

IDIRS += ./include \
         $(addsuffix /src,$(STATIC_LIBPATHS)) \
         /usr/local/include
LIBS += commons pthread utils

# 🔹 Librerías
LIBDIRS = $(STATIC_LIBPATHS) /usr/local/lib

# 🔹 Runtime (solo si usás shared, sino podés ignorar)
RUNDIRS =

OBJS = $(patsubst src/%.c,obj/%.o,$(SRCS_C))
OUT = $(call outname,$(NAME))

################################################################################

.PHONY: all
all: debug

.PHONY: debug
debug: CFLAGS = $(CDEBUG)
debug: $(OUT)

.PHONY: release
release: CFLAGS = $(CRELEASE)
release: $(OUT)

.PHONY: clean
clean:
	-rm -rfv bin/ obj/
	-for dir in $(STATIC_LIBPATHS); do $(MAKE) -C $$dir clean; done

################################################################################

$(OUT): $(OBJS) | $(dir $(OUT))
	$(call compile_out)

obj/%.o: src/%.c $(SRCS_H) $(DEPS) | $(dir $(OBJS))
	$(call compile_objs)

# 🔹 Compilar utils automáticamente
$(DEPS):
	$(MAKE) -C $(dir $@)

################################################################################

$(sort $(dir $(OUT) $(OBJS))):
	mkdir -pv $@