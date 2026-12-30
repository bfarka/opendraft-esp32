SHELL := /bin/bash

include versions.env

ZEPHYR_WS              := $(CURDIR)/.zephyr
ZEPHYR_VENV            := $(CURDIR)/.venv-zephyr
WEST                   := $(ZEPHYR_VENV)/bin/west
ZEPHYR_SDK_INSTALL_DIR ?= $(HOME)/.local/zephyr-sdk-$(ZEPHYR_SDK_VERSION)
XIAO_APP               := $(CURDIR)/firmware/xiao-ant-bridge
XIAO_BUILD             := $(XIAO_APP)/build
XIAO_BOARD             := xiao_ble/nrf52840

COVERAGE_DIR := $(CURDIR)/ci-logs
UNAME_S      := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
GCOV_CMD     := xcrun llvm-cov gcov
else
GCOV_CMD     := gcov
endif

C_CPP_DIRS  := src lib test firmware/xiao-ant-bridge/src
C_CPP_FILES := $(shell find $(C_CPP_DIRS) -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) 2>/dev/null)

.PHONY: help setup xiao-setup format format-check lint test coverage check-updates build-esp32 build-xiao build check clean

help: ## Show available targets
	@awk 'BEGIN {FS = ":.*## "} /^[a-zA-Z0-9_-]+:.*## / {printf "  %-16s %s\n", $$1, $$2}' $(MAKEFILE_LIST)

setup: xiao-setup ## Bootstrap local toolchains and west workspace
	@for tool in pio clang-format cppcheck gcovr ninja dtc; do \
		if command -v $$tool >/dev/null 2>&1; then \
			printf "  [ok] %s -> %s\n" "$$tool" "$$(command -v $$tool)"; \
		else \
			printf "  [missing] %s\n" "$$tool"; \
		fi; \
	done
	@if [ -d "$(ZEPHYR_SDK_INSTALL_DIR)" ]; then \
		printf "  [ok] ZEPHYR_SDK_INSTALL_DIR -> %s\n" "$(ZEPHYR_SDK_INSTALL_DIR)"; \
	else \
		printf "  [missing] ZEPHYR_SDK_INSTALL_DIR (%s)\n" "$(ZEPHYR_SDK_INSTALL_DIR)"; \
	fi

xiao-setup: ## Create .venv-zephyr and initialize .zephyr west workspace
	@if [ ! -x "$(WEST)" ]; then \
		python3 -m venv "$(ZEPHYR_VENV)" && \
		"$(ZEPHYR_VENV)/bin/pip" install --upgrade pip west; \
	fi
	@if [ ! -d "$(ZEPHYR_WS)/.west" ]; then \
		mkdir -p "$(ZEPHYR_WS)/app" && \
		cp "$(XIAO_APP)/west.yml" "$(ZEPHYR_WS)/app/west.yml" && \
		"$(WEST)" init -l "$(ZEPHYR_WS)/app" --mf west.yml; \
	else \
		cp "$(XIAO_APP)/west.yml" "$(ZEPHYR_WS)/app/west.yml"; \
	fi
	cd "$(ZEPHYR_WS)" && "$(WEST)" update --narrow -o=--depth=1
	@"$(ZEPHYR_VENV)/bin/pip" install -q -r "$(ZEPHYR_WS)/zephyr/scripts/requirements-base.txt"

format: ## Auto-format all C/C++ sources with clang-format
	clang-format -i $(C_CPP_FILES)

format-check: ## Check C/C++ formatting without modifying files
	clang-format --dry-run --Werror $(C_CPP_FILES)

lint: format-check ## Run formatting check, cppcheck static analysis, and script tests
	cppcheck \
		--enable=warning,performance,portability,style \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction \
		--inline-suppr \
		--error-exitcode=1 \
		-I lib/opendraft_core/include \
		$(C_CPP_DIRS)
	python3 -m unittest discover -s scripts -p 'test_*.py'

check-updates: ## Check pinned SDK versions against latest upstream releases
	python3 scripts/sdk_updates.py check

test: ## Run host unit tests with ASan/UBSan (and LSan on Linux)
	pio test -e native

coverage: ## Run host unit tests with gcovr line & branch coverage report (lib/)
	@command -v gcovr >/dev/null 2>&1 || { echo "gcovr not found. Install via 'brew install gcovr' or 'pip install gcovr'."; exit 1; }
	@mkdir -p "$(COVERAGE_DIR)"
	@find .pio/build/native_coverage -name '*.gcda' -delete 2>/dev/null || true
	pio test -e native_coverage
	gcovr \
		--root . \
		--object-directory .pio/build/native_coverage \
		--gcov-executable "$(GCOV_CMD)" \
		--filter 'lib/' \
		--print-summary \
		--txt-metric line \
		--txt "$(COVERAGE_DIR)/coverage-summary.txt" \
		--json-summary "$(COVERAGE_DIR)/coverage-summary.json"
	@cat "$(COVERAGE_DIR)/coverage-summary.txt"

build-esp32: ## Build ESP32-C6-DevKitM-1 firmware
	pio run -e esp32-c6-devkitm-1

build-xiao: ## Build XIAO nRF52840 Zephyr + RadiANT firmware (UF2)
	@test -x "$(WEST)" || { echo "Run 'make xiao-setup' first."; exit 1; }
	@test -d "$(ZEPHYR_SDK_INSTALL_DIR)" || { echo "ZEPHYR_SDK_INSTALL_DIR not found: $(ZEPHYR_SDK_INSTALL_DIR)"; exit 1; }
	ZEPHYR_BASE="$(ZEPHYR_WS)/zephyr" \
	ZEPHYR_SDK_INSTALL_DIR="$(ZEPHYR_SDK_INSTALL_DIR)" \
	"$(WEST)" build -b "$(XIAO_BOARD)" -d "$(XIAO_BUILD)" "$(XIAO_APP)" --pristine=auto
	grep -q "^CONFIG_RADIANT_BACKEND_NRF=y$$" "$(XIAO_BUILD)/zephyr/.config"
	test -f "$(XIAO_BUILD)/zephyr/zephyr.uf2"
	@echo "XIAO build verified: CONFIG_RADIANT_BACKEND_NRF=y and zephyr.uf2 present"

build: build-esp32 build-xiao ## Build both ESP32-C6 and XIAO nRF52840 firmwares

check: lint test coverage build ## Full quality guard (lint + test + coverage + build both MCUs)

clean: ## Remove build outputs
	rm -rf .pio/build "$(XIAO_BUILD)" ci-logs
