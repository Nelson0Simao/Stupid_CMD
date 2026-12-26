# Makefile — my_shell (red team edition)
# Compila estático com musl: binário único, roda em qualquer Linux x86_64.

CC      := musl-gcc
CFLAGS  := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wstrict-prototypes \
           -std=c11 -D_POSIX_C_SOURCE=200809L -Iinclude -Os -g0 \
           -fstack-protector-all -D_FORTIFY_SOURCE=2
LDFLAGS := -static
LDLIBS  :=

SRCDIR  := src
OBJDIR  := obj
BINDIR  := bin

TARGET  := $(BINDIR)/my_shell
SRC     := $(wildcard $(SRCDIR)/*.c)
OBJ     := $(patsubst $(SRCDIR)/%.c,$(OBJDIR)/%.o,$(SRC))

.PHONY: all clean run static-check

all: $(TARGET)

$(TARGET): $(OBJ) | $(BINDIR)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@ $(LDLIBS)

# Regra geral (para os nossos arquivos, com flags rigorosas)
$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Regra especial para linenoise.c (biblioteca externa, sem -Wconversion)
$(OBJDIR)/linenoise.o: $(SRCDIR)/linenoise.c | $(OBJDIR)
	$(CC) $(CFLAGS) -Wno-conversion -Wno-sign-conversion -c $< -o $@

$(BINDIR) $(OBJDIR):
	mkdir -p $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(OBJDIR) $(BINDIR)

# Verifica se o binário é realmente estático
static-check: $(TARGET)
	@file $(TARGET)
	@ldd $(TARGET) 2>&1 || true
