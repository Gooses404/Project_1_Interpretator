CC ?= gcc
CFLAGS = -Wall -Wextra -std=c23 -D_POSIX_C_SOURCE=200809L -Isrc -Ihrs -Isrc/reader
TARGET = mysh
BUILD_DIR = build

SRCS = src/main.c \
       src/commands.c \
       src/reader/lexer.c \
       src/reader/parser.c \
       src/reader/editor.c \
       src/executor.c \
       src/signals.c \
       src/commands_list/buildin.c \
       src/jobs.c

OBJS = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))

.PHONY: all debug clean run testrun

# Стандартная сборка с оптимизацией
all: CFLAGS += -O2
all: $(TARGET)

# Отладочная цель с AddressSanitizer и отладочными символами по ТЗ
debug: CFLAGS += -g -fsanitize=address,undefined
debug: clean $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)
testrun: $(TARGET)
	./$(TARGET) --dump-ast --dump-tokens
clean:
	rm -rf $(BUILD_DIR)/src $(OBJS) $(TARGET)
