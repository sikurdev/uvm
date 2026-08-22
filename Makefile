BUILD_DIR ?= build
CMAKE ?= cmake

.PHONY: all configure test assemble run clean

all: configure
	$(CMAKE) --build $(BUILD_DIR) --parallel

configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release

test: all
	ctest --test-dir $(BUILD_DIR) --output-on-failure --no-tests=error

assemble: all
	$(BUILD_DIR)/uasm examples/fib20.uasm $(BUILD_DIR)/fib20.uvm

run: assemble
	$(BUILD_DIR)/uvm $(BUILD_DIR)/fib20.uvm

clean:
	$(CMAKE) -E remove_directory $(BUILD_DIR)
