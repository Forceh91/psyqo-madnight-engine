TARGET = engine-tests
TYPE = ps-exe

SRCS = \
	entry.cpp \

rwildcard=$(wildcard $1$2) $(foreach d,$(wildcard $1*),$(call rwildcard,$d/,$2))
SRCS += $(call rwildcard,./,test_*.cpp)

CXXFLAGS = -std=c++20

CPPFLAGS += -I../../src

# Listed before the includes below, which pull in common.mk: the elf rule's
# prerequisites are expanded when it is read, and the includes add their
# libraries after that point.
LIBRARIES += $(abspath ../../third_party/nugget/psyqo/snitch)/libsnitch.a
LIBRARIES += $(abspath ../..)/libmadnight-engine.a
LIBRARIES += $(abspath ../../third_party/nugget/psyqo-paths)/libpsyqo-paths.a

# snitch.mk first: it has sources of its own to add before common.mk.
include ../../third_party/nugget/psyqo/snitch.mk
include ../../third_party/nugget/psyqo-paths/psyqo-paths.mk
include ../../madnight-engine.mk
