# Huffman Compressor - Makefile

CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11
TARGET = huffman
OBJS = main.o huffman.o compress.o decompress.o

# Windows 下自动加 .exe 后缀
ifeq ($(OS),Windows_NT)
    TARGET_EXT = .exe
else
    TARGET_EXT =
endif

.PHONY: all clean

all: $(TARGET)$(TARGET_EXT)

$(TARGET)$(TARGET_EXT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c huffman.h
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f $(OBJS) $(TARGET) $(TARGET).exe 2>/dev/null
