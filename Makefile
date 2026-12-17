BUILD_DIR := build

.PHONY: run build clean

run: build
	./$(BUILD_DIR)/arkanoid/arkanoid

# Configured once, then cmake --build reconfigures by itself when needed.
# -Wno-dev and -Wno-deprecated hide warnings about raylib's own CMake files.
$(BUILD_DIR)/Makefile:
	cmake -S . -B $(BUILD_DIR) -Wno-dev -Wno-deprecated

build: $(BUILD_DIR)/Makefile
	cmake --build $(BUILD_DIR) --parallel

clean:
	cmake -E rm -rf $(BUILD_DIR)
