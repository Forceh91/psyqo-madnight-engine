# make        builds the game. With files in assets/, it reads them off your computer,
#             which is what PCSX-Redux runs with -pcdrv.
# make disc   builds a bootable disc, build/billboards-particles.cue, for other emulators and consoles.
# make clean  deletes what was built, the engine included.
NAME = billboards-particles
TYPE = ps-exe
BUILD ?= ReleaseFast

# The engine is a submodule in a game of its own, and two directories up in the engine's repository.
ENGINE := $(if $(wildcard madnight_engine/madnight-engine.mk),madnight_engine,../..)

rwildcard = $(wildcard $1$2) $(foreach d,$(wildcard $1*),$(call rwildcard,$d/,$2))
SRCS := $(call rwildcard,src/,*.cpp)
ASSETS := $(call rwildcard,assets/,*)

ifeq ($(DISC),1)
TARGET = build/$(NAME)-disc
else
TARGET = build/$(NAME)
ifneq ($(strip $(ASSETS)),)
# The engine has to be built with this too, so it is exported.
export DEFINES += PCDRV
all: build/assets.bin
endif
endif

# Before version 4.2, and macOS comes with 3.81, make doesn't notice that DEFINES
# changed. Everything that was built the other way is deleted here instead.
ifneq ($(filter 3.% 4.0 4.0.% 4.1 4.1.%,$(MAKE_VERSION)),)
ifeq ($(filter clean disc,$(MAKECMDGOALS)),)
MODE := $(if $(filter PCDRV,$(DEFINES)),pcdrv,disc)
MODE_FILES := .mode.dep $(ENGINE)/.mode.dep
ifneq ($(shell cat $(MODE_FILES) 2>/dev/null),$(MODE) $(MODE))
$(shell $(MAKE) clean KEEP=build >&2; for f in $(MODE_FILES); do echo $(MODE) > $$f; done)
endif
endif
endif

# For #include <render/renderer.hh> and the other headers of the engine, and for psyqo's.
CPPFLAGS += -I$(ENGINE)/src -I$(ENGINE)/third_party/nugget
CXXFLAGS = -std=c++20

# nugget's word-at-a-time memcpy and memset
LDFLAGS += -Wl,-wrap,memcpy -Wl,-wrap,memset

include $(ENGINE)/madnight-engine.mk

# python.org's installer for Windows has no python3.
ifeq ($(OS),Windows_NT)
PYTHON ?= $(if $(filter 1,$(shell python3 -c "print(1)")),python3,$(if $(filter 1,$(shell python -c "print(1)")),python,py))
endif
PYTHON ?= python3
MAKE_IMAGE := $(ENGINE)/tools/make_image.py

build/assets.bin: $(MAKE_IMAGE) $(ASSETS)
	$(PYTHON) -I $(MAKE_IMAGE) assets $@

ifeq ($(DISC),1)
build/$(NAME).cue: $(MAKE_IMAGE) $(ASSETS) $(TARGET).$(TYPE)
	$(PYTHON) -I $(MAKE_IMAGE) assets $@ --exe $(TARGET).$(TYPE)
endif

disc:
	$(MAKE) DISC=1 DEFINES="$(filter-out PCDRV,$(DEFINES))" build/$(NAME).cue

clean::
	rm -rf $(filter-out $(KEEP),build) build_*.link.dep

.PHONY: disc
