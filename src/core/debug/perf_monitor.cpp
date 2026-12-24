/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "perf_monitor.hh"
#include "../../render/renderer.hh"
#include "psyqo/alloc.h"

void PerfMonitor::Init(void) {
	m_heapSizeText = m_perfMontiorHUD.AddTextHUDElement(TextHUDElement("HEAP", {.pos = {5, 0}, .size = {100, 100}}));
	m_heapSizeText->SetFont(Renderer::Instance().SystemFont());

	m_fpsText = m_perfMontiorHUD.AddTextHUDElement(TextHUDElement("FPS", {.pos = {5, 15}, .size = {100, 100}}));
	m_fpsText->SetFont(Renderer::Instance().SystemFont());

	m_allocatorText = m_perfMontiorHUD.AddTextHUDElement(TextHUDElement("BUMP", {.pos = {5, 30}, .size = {100, 100}}));
	m_allocatorText->SetFont(Renderer::Instance().SystemFont());
	m_hasInitialized = true;
}

void PerfMonitor::Render(uint32_t deltaTime) {
	if (!m_hasInitialized) {
		Init();
	}

	char heapSize[GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN];
	snprintf(heapSize, GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN, "Heap Used: %d",
			 (int)((uint8_t*)psyqo_heap_end() - (uint8_t*)psyqo_heap_start()));
	m_heapSizeText->SetDisplayText(heapSize);

	// a frame's usage is read when its buffer comes round again, so this is a frame or two behind
	auto& renderer = Renderer::Instance();
	char allocatorStr[GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN];
	snprintf(allocatorStr, GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN, "Bump: %u (peak %u/%u)",
			 (unsigned)renderer.LastFrameAllocatorBytes(), (unsigned)renderer.PeakAllocatorBytes(),
			 (unsigned)BUMP_ALLOCATOR_BYTES);
	m_allocatorText->SetDisplayText(allocatorStr);

	m_deltaTimeAccum += deltaTime;
	m_frameCount++;
	if (m_frameCount >= 30) {
		auto avgDelta = 1.0_fp * m_deltaTimeAccum / m_frameCount;
		auto fps = 1.0_fp * Renderer::Instance().GPU().getRefreshRate() / avgDelta;
		char fpsStr[GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN];
		snprintf(fpsStr, GAMEPLAY_HUD_ELEMENT_MAX_STR_LEN, "FPS: %d (%d/%d GO)", fps.integer(), m_renderedGameObjects,
				 m_totalGameObjects);
		m_fpsText->SetDisplayText(fpsStr);
		m_deltaTimeAccum = 0;
		m_frameCount = 0;
	}

	m_perfMontiorHUD.Render();
}
