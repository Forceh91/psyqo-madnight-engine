/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "psyqo/advancedpad.hh"
#include "psyqo/primitives/common.hh"
#include <EASTL/fixed_string.h>
#include <EASTL/span.h>

#include "../../render/colour.hh"
#include "../hud/sprite_hud_element.hh"
#include "../hud/text_hud_element.hh"
#include "menu_defines.hh"

class MenuItem {
	bool m_isEnabled = true;
	eastl::fixed_string<char, MENU_MAX_NAME_LEN> m_name = "";
	eastl::function<void(void)> m_onConfirm;
	eastl::function<void(const psyqo::AdvancedPad::Button)> m_onInput;
	psyqo::Rect m_rect = {0};

	SpriteHUDElement m_sprite = SpriteHUDElement("", {0, 0});
	TextHUDElement m_text = TextHUDElement("", {0, 0});

	psyqo::Color m_defaultTextColour = COLOUR_WHITE;
	psyqo::Color m_selectedTextColour = COLOUR_YELLOW;

  public:
	MenuItem(const eastl::string_view& name, psyqo::Rect posSizeRect) : m_name(name.data(), name.length()) {
		m_rect = posSizeRect;
	};

	MenuItem(const eastl::string_view& name, const eastl::string_view& text, psyqo::Rect posSizeRect)
		: MenuItem(name, posSizeRect) {
		m_text = TextHUDElement("", {0, 0});
		m_text.SetDisplayText(text);
		m_rect = posSizeRect;
	};

	MenuItem(const eastl::string_view& name, const eastl::string_view& text, psyqo::Rect posSizeRect,
			 psyqo::Color defaultTextColour, psyqo::Color selectedTextColour)
		: MenuItem(name, text, posSizeRect) {
		m_defaultTextColour = defaultTextColour;
		m_selectedTextColour = selectedTextColour;
	};

	~MenuItem() = default;

	void Enable() { m_isEnabled = true; }
	void Disable() { m_isEnabled = false; }
	constexpr bool IsEnabled() { return m_isEnabled; }
	void Render(const psyqo::Rect parentRect, const bool isSelected, FontBin* fallbackFont);

	void SetSpriteElement(const SpriteHUDElement& sprite) { m_sprite = sprite; }
	void SetFont(FontBin* font) { m_text.SetFont(font); }
	void SetTextElement(const TextHUDElement& text) { m_text = text; }
	void SetText(const eastl::string_view& text) { m_text.SetDisplayText(text); }
	void SetTextAlignment(const TextAlignment alignment) { m_text.SetTextAlignment(alignment); }
	void SetAutoWrap(const bool wrap) { m_text.SetAutoWrap(wrap); }
	void SetMaxWidth(const uint16_t width) { m_text.SetMaxWidth(width); }
	void SetTextColour(const psyqo::Color colour) { m_text.SetColour(colour); }
	void SetPositionSize(psyqo::Rect rect) { m_text.SetPositionSize(rect); }
	void SetOnConfirm(eastl::function<void(void)> callback) { m_onConfirm = eastl::move(callback); }
	// make sure that you have entries in `menuItemCustom` via `Menu::SetControllerBindings` or
	// `Menu::SetCustomInputCallbackButtons` before using this
	void SetOnInputCallback(eastl::function<void(const psyqo::AdvancedPad::Button)> callback) {
		m_onInput = eastl::move(callback);
	}
	void Confirm(void) {
		if (m_onConfirm) {
			m_onConfirm();
		}
	}
	void InputCallback(const psyqo::AdvancedPad::Button button) {
		if (m_onInput) {
			m_onInput(button);
		}
	};
};
