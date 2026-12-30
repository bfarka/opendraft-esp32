SHELL := /bin/bash

include versions.env

ZEPHYR_WS              := $(CURDIR)/.zephyr
ZEPHYR_VENV            := $(CURDIR)/.venv-zephyr
WEST                   := $(ZEPHYR_VENV)/bin/west
ZEPHYR_SDK_INSTALL_DIR ?= $(HOME)/.local/zephyr-sdk-$(ZEPHYR_SDK_VERSION)
XIAO_APP               := $(CURDIR)/firmware/xiao-ant-bridge
XIAO_BUILD             := $(XIAO_APP)/build
XIAO_BOARD             := xiao_ble/nrf52840

WEBUI_DIR              := $(CURDIR)/webui
WEBUI_DIST             := $(WEBUI_DIR)/dist
WEBUI_GEN_HEADER       := $(CURDIR)/.pio/generated/include/opendraft/webui_assets_gen.h

COVERAGE_DIR := $(CURDIR)/ci-logs
UNAME_S      := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
GCOV_CMD     := xcrun llvm-cov gcov
else
GCOV_CMD     := gcov
endif

C_CPP_DIRS  := src lib test firmware/xiao-ant-bridge/src
C_CPP_FILES := $(shell find $(C_CPP_DIRS) -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) 2>/dev/null)

.PHONY: help setup xiao-setup webui-setup dev-webui build-webui format format-cpp format-webui \
        format-check format-check-cpp format-check-webui lint lint-cpp lint-webui \
        test test-esp32 test-webui coverage coverage-esp32 coverage-webui \
        check-updates build-esp32 build-xiao build check clean

help: ## Show available targets
	@awk 'BEGIN {FS = ":.*## "} /^[a-zA-Z0-9_-]+:.*## / {printf "  %-18s %s\n", $$1, $$2}' $(MAKEFILE_LIST)

setup: xiao-setup webui-setup ## Bootstrap local toolchains, west workspace, and WebUI deps
	@for tool in pio clang-format cppcheck gcovr ninja dtc node npm; do \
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

webui-setup: ## Install WebUI npm dependencies
	@if [ ! -d "$(WEBUI_DIR)/node_modules" ]; then \
		if [ -f "$(WEBUI_DIR)/package-lock.json" ]; then \
			npm --prefix "$(WEBUI_DIR)" ci; \
		else \
			npm --prefix "$(WEBUI_DIR)" install; \
		fi; \
	fi

dev-webui: webui-setup ## Run local WebUI dev server with stateful mock ESP32 API
	npm --prefix "$(WEBUI_DIR)" run dev

build-webui: webui-setup ## Build WebUI and generate gzipped C++ header for ESP32 flash
	npm --prefix "$(WEBUI_DIR)" run build
	python3 scripts/embed_webui.py "$(WEBUI_DIST)" "$(WEBUI_GEN_HEADER)"

format-cpp: ## Auto-format all C/C++ sources with clang-format
	clang-format -i $(C_CPP_FILES)

format-webui: webui-setup ## Auto-format WebUI sources with Biome
	npm --prefix "$(WEBUI_DIR)" run format

format: format-cpp format-webui ## Auto-format all C/C++ and WebUI sources

format-check-cpp: ## Check C/C++ formatting without modifying files
	clang-format --dry-run --Werror $(C_CPP_FILES)

format-check-webui: webui-setup ## Check WebUI formatting without modifying files
	npm --prefix "$(WEBUI_DIR)" run format:check

format-check: format-check-cpp format-check-webui ## Check C/C++ and WebUI formatting

lint-cpp: format-check-cpp ## Run C/C++ formatting, cppcheck static analysis, and script tests
	cppcheck \
		--enable=warning,performance,portability,style \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction \
		--inline-suppr \
		--error-exitcode=1 \
		-I lib/opendraft_core/include \
		-I lib/config/include \
		-I lib/ota/include \
		-I lib/wifi/include \
		-I lib/webui/include \
		$(C_CPP_DIRS)
	python3 -m unittest discover -s scripts -p 'test_*.py'

lint-webui: webui-setup ## Run Biome check and strict TypeScript typecheck on WebUI
	npm --prefix "$(WEBUI_DIR)" run lint
	npm --prefix "$(WEBUI_DIR)" run typecheck

lint: lint-cpp lint-webui ## Run all C/C++, Python script, and WebUI lint checks

check-updates: ## Check pinned SDK versions against latest upstream releases
	python3 scripts/sdk_updates.py check

test-esp32: ## Run host C++ unit tests with ASan/UBSan (and LSan on Linux)
	pio test -e native

test-webui: webui-setup ## Run WebUI Vitest unit tests
	npm --prefix "$(WEBUI_DIR)" run test

test: test-esp32 test-webui ## Run all native C++ and WebUI unit tests

coverage-esp32: ## Run host C++ unit tests with gcovr coverage report (lib/)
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

coverage-webui: webui-setup ## Run WebUI Vitest suite with V8 coverage report (webui/src/)
	@mkdir -p "$(COVERAGE_DIR)"
	npm --prefix "$(WEBUI_DIR)" run coverage
	python3 scripts/format_vitest_coverage.py \
		"$(COVERAGE_DIR)/webui-coverage/coverage-summary.json" \
		"$(COVERAGE_DIR)/webui-coverage-summary.json" \
		"$(COVERAGE_DIR)/webui-coverage-summary.txt"
	@cat "$(COVERAGE_DIR)/webui-coverage-summary.txt"

coverage: coverage-esp32 coverage-webui ## Run native C++ and WebUI coverage reports

build-esp32: build-webui ## Build WebUI assets and ESP32-C6-DevKitM-1 firmware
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

build: build-esp32 build-xiao ## Build both ESP32-C6 (+WebUI) and XIAO nRF52840 firmwares

check: lint test coverage build ## Full quality guard (lint + test + coverage + build both MCUs)

clean: ## Remove build outputs
	rm -rf .pio/build .pio/generated "$(WEBUI_DIST)" "$(XIAO_BUILD)" ci-logs
