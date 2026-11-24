CMAKE ?= cmake
CTEST ?= ctest
PROGRAM ?= tests/demo.prg
BUILD ?= build
.PHONY: all configure demo bench test generate clean
all: demo
configure:
	$(CMAKE) -S . -B "$(BUILD)" -DCMAKE_BUILD_TYPE=Release
generate: configure
	$(CMAKE) --build "$(BUILD)" --target acspl
	"./$(BUILD)/acspl" compile "$(PROGRAM)" "$(BUILD)/generated"
demo: configure
	$(CMAKE) --build "$(BUILD)" --target acspl
	"./$(BUILD)/acspl"
bench: demo
test: configure
	$(CMAKE) --build "$(BUILD)"
	$(CTEST) --test-dir "$(BUILD)" --output-on-failure
clean:
	$(CMAKE) --build "$(BUILD)" --target clean
