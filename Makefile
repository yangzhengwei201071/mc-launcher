CC      ?= cc
CFLAGS  ?= -Wall -Wextra -O2 -std=c11
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
LIBS    = -lcurl -lcjson -lzip

ifeq ($(OS),Windows_NT)
TARGET  = mc-launcher.exe
else
TARGET  = mc-launcher
endif
SRCS    = main.c download.c json_util.c natives.c launch.c path_utils.c
OBJS    = $(SRCS:.c=.o)
TEST_TARGET = tests/test_path_utils

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TEST_TARGET): tests/test_path_utils.c path_utils.c path_utils.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. -o $@ tests/test_path_utils.c path_utils.c

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -f $(OBJS) $(TARGET) $(TEST_TARGET)

.PHONY: all clean test


