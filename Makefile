BUILD_DIR := build

.PHONY: run build clean

run: build
	./$(BUILD_DIR)/arkanoid/arkanoid

build:
	cmake -S . -B $(BUILD_DIR)
	cmake --build $(BUILD_DIR) --parallel

clean:
	cmake -E rm -rf $(BUILD_DIR)
