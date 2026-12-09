CC ?= clang
CFLAGS ?= -shared -O2 -Wall -Wextra -Werror
LIBS := -lpsapi -luser32
TARGET := dist/CarControls.asi
SRC := src/CarControls.c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRC)
	@mkdir -p dist
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

clean:
	@rm -rf dist
