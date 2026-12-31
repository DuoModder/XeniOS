/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Xenia Emulator. All rights reserved.                        *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * 2026 Steam Controller (Bluetooth LE, VID:PID 28DE:1303) on iOS.
 *
 * SteamControllerKit (MIT, see SteamControllerKit/LICENSE and CREDITS.md) reads
 * the pad over CoreBluetooth. This bridge turns its samples into an SDL virtual
 * gamepad, so XeniOS's existing SDL input driver sees it like any other
 * controller, and exposes the same state to the launcher's menu navigation.
 */

#ifndef XENIA_HID_STEAM_XENIOS_STEAM_CONTROLLER_H_
#define XENIA_HID_STEAM_XENIOS_STEAM_CONTROLLER_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Button ids shared with XeniosSteamControllerBridge.swift.
enum XeniosSteamButton {
  XENIOS_STEAM_BUTTON_SOUTH = 0,
  XENIOS_STEAM_BUTTON_EAST = 1,
  XENIOS_STEAM_BUTTON_WEST = 2,
  XENIOS_STEAM_BUTTON_NORTH = 3,
  XENIOS_STEAM_BUTTON_LEFT_BUMPER = 4,
  XENIOS_STEAM_BUTTON_RIGHT_BUMPER = 5,
  XENIOS_STEAM_BUTTON_LEFT_STICK = 6,
  XENIOS_STEAM_BUTTON_RIGHT_STICK = 7,
  XENIOS_STEAM_BUTTON_MENU = 8,
  XENIOS_STEAM_BUTTON_VIEW = 9,
  XENIOS_STEAM_BUTTON_GUIDE = 10,
  XENIOS_STEAM_BUTTON_QUICK_ACCESS = 11,
  XENIOS_STEAM_BUTTON_DPAD_UP = 12,
  XENIOS_STEAM_BUTTON_DPAD_DOWN = 13,
  XENIOS_STEAM_BUTTON_DPAD_LEFT = 14,
  XENIOS_STEAM_BUTTON_DPAD_RIGHT = 15,
};

// Starts SteamControllerKit on the main thread (asks for Bluetooth permission
// the first time). Safe to call more than once.
void XeniosSteamControllerStart(void);

// Called from Swift (main queue). Sticks are -1...1 with positive Y up;
// triggers are 0...1. slot is the kit's SDL-style pad index (first pad 0).
void XeniosSteamControllerSetConnectedMask(int32_t mask);
void XeniosSteamControllerSetButton(int32_t slot, int32_t button,
                                    int32_t pressed);
void XeniosSteamControllerSetLeftStick(int32_t slot, float x, float y);
void XeniosSteamControllerSetRightStick(int32_t slot, float x, float y);
void XeniosSteamControllerSetTriggers(int32_t slot, float left, float right);

// Called from the SDL input thread after SDL_PumpEvents(): attaches, updates
// or detaches the SDL virtual gamepads to match the Steam pads.
void XeniosSteamControllerPumpSDL(void);

// Called from the SDL input thread after it quit the gamepad subsystem.
void XeniosSteamControllerSDLStopped(void);

// Launcher menu navigation (library, sheets) when no game is running.
// Fills an X_INPUT_STATE-style snapshot of the first connected Steam pad.
// Returns false when no Steam pad is connected.
bool XeniosSteamControllerReadMenuState(uint16_t* buttons,
                                        uint8_t* left_trigger,
                                        uint8_t* right_trigger,
                                        int16_t* thumb_lx, int16_t* thumb_ly,
                                        int16_t* thumb_rx, int16_t* thumb_ry);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // XENIA_HID_STEAM_XENIOS_STEAM_CONTROLLER_H_
