# Included by the engine's Makefile and by madnight-engine.mk, because the engine and the game have to
# agree on this one: it changes the layout of Renderer. See m_faceLoop in src/render/renderer.hh.
ifneq ($(filter SmallDebug Coverage,$(BUILD)),)
CPPFLAGS += -DFACE_LOOP_STACK_IN_RAM
endif
