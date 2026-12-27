CMAKE_UTILS_DEFAULT_BUILD_TYPE := Release
include deps/cmake-utils/make/cmake.mk

.PHONY: help docs

help:
	@echo 'Targets: all build configure reconfigure test install uninstall clean distclean rebuild docs help'
	@echo 'Options: DEBUG=$(DEBUG) RELEASE=$(RELEASE) BUILD_TYPE=$(BUILD_TYPE) BUILD_DIR=$(BUILD_DIR) PREFIX=$(PREFIX) DESTDIR=$(DESTDIR) JOBS=$(JOBS) CMAKE_ARGS=...'

docs:
	uv run --with-requirements docs/requirements.txt python docs/sync_header_inventory.py
	uv run --with-requirements docs/requirements.txt sphinx-build --keep-going -b html docs docs/_build/html
