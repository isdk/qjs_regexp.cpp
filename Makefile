# ==========================================
# QuickRegExp Makefile
# ==========================================

# Compiler Settings
CXX      := g++
CC       := gcc
CXXFLAGS := -std=c++11 -O2 -Wall -Wextra -Isrc -Ivendor/quickjs
CFLAGS   := -O2 -Wall -Wextra -Wno-sign-compare -Wno-unused-parameter -Ivendor/quickjs -DCONFIG_VERSION=\"2024-01-01\"

# Directories
SRC_DIR   := src
TEST_DIR  := test
QJS_DIR   := vendor/quickjs
BUILD_DIR := build

# QuickJS Dependencies
QJS_SRCS := $(QJS_DIR)/libregexp.c \
            $(QJS_DIR)/libunicode.c \
            $(QJS_DIR)/cutils.c

QJS_OBJS := $(QJS_SRCS:%.c=$(BUILD_DIR)/%.o)

# Test Target
TARGET   := $(BUILD_DIR)/test_runner
TEST_SRC := $(TEST_DIR)/test_quick_regexp.cpp

# ==========================================
# Rules
# ==========================================

.PHONY: all clean test check-vendor

all: $(TARGET)

# Link the test runner
$(TARGET): $(TEST_SRC) $(QJS_OBJS)
	@echo "Linking $@"
	$(CXX) $(CXXFLAGS) $^ -o $@

# Compile QuickJS C files
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "Compiling $<"
	$(CC) $(CFLAGS) -c $< -o $@

# Run tests
test: $(TARGET)
	@echo "Running tests..."
	@./$(TARGET)

# Clean build artifacts
clean:
	rm -rf ./$(BUILD_DIR)

# Check if QuickJS sources exist
check-vendor:
	@if [ ! -f "$(QJS_DIR)/libregexp.c" ]; then \
		echo "Error: QuickJS sources not found in $(QJS_DIR)."; \
		echo "Please run: git submodule update --init --recursive"; \
		echo "Or manually copy the required files to $(QJS_DIR)."; \
		exit 1; \
	fi