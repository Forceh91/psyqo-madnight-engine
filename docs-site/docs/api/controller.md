---
title: Controller
sidebar_position: 6
---

# Controller

`src/controller/controller.hh` has a small helper on top of `psyqo::AdvancedPad` for reading analog sticks, reached as `g_madnightEngine.m_controllerHelper`. Buttons and events come from `g_madnightEngine.m_input` (the `AdvancedPad`) as usual.

## Reading an analog stick

`GetNormalizedAnalogStickInput(pad, stick)` returns a stick axis as a signed number centred on zero, roughly -128 to 127. The `stick` argument is one of `ControllerHelper::RightStickX`, `RightStickY`, `LeftStickX` or `LeftStickY`. The Y axes are flipped so pushing the stick up gives a positive number.

```cpp
constexpr auto pad = psyqo::AdvancedPad::Pad::Pad1a;
auto &controller = g_madnightEngine.m_controllerHelper;

int rx = controller.GetNormalizedAnalogStickInput(pad, ControllerHelper::RightStickX);
int ry = controller.GetNormalizedAnalogStickInput(pad, ControllerHelper::RightStickY);

if (ry != 0) camera.UpdateOrbitAngles(ry * ORBIT_SPEED, 0, deltaTime);
if (rx != 0) camera.UpdateOrbitAngles(0, rx * ORBIT_SPEED, deltaTime);
```

If the pad is not connected, or is not in analog mode, it returns `0`, so you do not need to check first.

## Defaulting to analog mode

A DualShock powers up in digital mode, so its sticks read `0` until the player pushes the Analog button. A game that prefers the sticks can ask for analog mode once, for example at the start of its `InitialLoad`:

```cpp
g_madnightEngine.m_controllerHelper.init(true);
```

Every pad that is connected is switched to analog mode, and so is any pad plugged in later. The engine doesn't call `init` itself, and `init()` without `true` leaves pads alone.

- The player can still turn analog mode off with the Analog button. The pad then stays digital until it is unplugged.
- The switch takes a few frames, so read the sticks every frame instead of checking for an analog pad once.
- Digital pads, and older analog pads that software can't switch, keep working in the mode they are in.
- To change it later, for example from an options menu, call `DefaultToAnalog()` or `DefaultToAnalog(false)`. The second one stops asking, it doesn't put pads back in digital mode.

## Deadzone

The value is the raw reading with no deadzone applied, so a stick at rest rarely reads exactly zero. Apply a threshold yourself. The header gives you starting values: `ANALOG_STICK_DEADZONE`, `ANALOG_STICK_DEADZONE_X` and `ANALOG_STICK_DEADZONE_Y`, all 16, and `ANALOG_STICK_MAX_INPUT` (127).

```cpp
int rx = controller.GetNormalizedAnalogStickInput(pad, ControllerHelper::RightStickX);
if (rx > -ANALOG_STICK_DEADZONE_X && rx < ANALOG_STICK_DEADZONE_X) rx = 0;
```

## Limits

- The engine's own button handling (menus, the [debug menu](./core.md#debugmenu)) does not check which pad an event came from. On a multitap, any connected pad can drive them.
