/*
 * Copyright (C) 2025-2026 Matt Hadden / Madnight Games
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once
#include <psyqo/advancedpad.hh>

static constexpr uint8_t ANALOG_STICK_DEADZONE = 16;
static constexpr uint8_t ANALOG_STICK_DEADZONE_X = 16;
static constexpr uint8_t ANALOG_STICK_DEADZONE_Y = 16;
// analog sticks are in the range of [-128,127]
static constexpr uint8_t ANALOG_STICK_MAX_INPUT = 127;

class ControllerHelper final {
  public:
	enum AnalogStickIndex { RightStickX, RightStickY, LeftStickX, LeftStickY };

	// For the game to call once, the engine does not. Pass true to start with DefaultToAnalog().
	void init(bool defaultToAnalog = false);
	// Puts pads in analog mode as they get connected. The player can still turn it off with the Analog button.
	void DefaultToAnalog(bool enabled = true);
	int GetNormalizedAnalogStickInput(psyqo::AdvancedPad::Pad pad, uint8_t index);
};
