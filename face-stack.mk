# Included by the engine's Makefile and by madnight-engine.mk, because the engine and the game have to
# agree on this one: it changes the layout of Renderer. See m_faceLoop in src/render/renderer.hh.
# SmallDebug and Coverage are nugget's -Og builds. A game can have some of its own, in CPPFLAGS_<build>.
ifneq ($(filter SmallDebug Coverage,$(BUILD))$(filter -Og,$(CPPFLAGS_$(BUILD))),)
CPPFLAGS += -DFACE_LOOP_STACK_IN_RAM
endif
