TARGET := lc3
CC := clang
CFLAGS := -Wall -Wextra -Wpedantic -O2 -DNDEBUG
SRC_DIR := .

all:
	$(CC) $(CFLAGS) -o $(TARGET) main.c

clean:
	rm lc3
 
