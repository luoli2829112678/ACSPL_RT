CMAKE ?= cmake
PROGRAM ?= examples/axis_motion.pro
BUILD ?= build
.PHONY: all configure demo generate clean
all: demo
configure:
	$(CMAKE) -S . -B "$(BUILD)" -DCMAKE_BUILD_TYPE=Release
generate: configure
	$(CMAKE) --build "$(BUILD)" --target HRAPL_Test
	"./$(BUILD)/HRAPL_Test" compile "$(PROGRAM)" "$(BUILD)/generated"
demo: configure
	$(CMAKE) --build "$(BUILD)" --target HRAPL_Test
	"./$(BUILD)/HRAPL_Test"
clean:
	$(CMAKE) --build "$(BUILD)" --target clean
