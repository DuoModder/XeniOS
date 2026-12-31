/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Xenia Emulator. All rights reserved.                        *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 */

#include "xenia/hid/steam/xenios_steam_controller.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include <SDL3/SDL.h>

#include "xenia/base/logging.h"
#include "xenia/hid/input.h"

namespace {

constexpr int kSlotCount = 4;

// Virtual joystick button index == SDL_GamepadButton value when every button
// from SOUTH through DPAD_RIGHT is present (SDL's virtual gamepad mapping
// assigns indices in SDL_GamepadButton order).
constexpr int kVirtualButtonCount = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
constexpr int kVirtualAxisCount = SDL_GAMEPAD_AXIS_COUNT;

struct PadState {
  bool connected = false;
  uint32_t buttons = 0;  // 1 << XeniosSteamButton
  float left_x = 0.0f;
  float left_y = 0.0f;  // positive up
  float right_x = 0.0f;
  float right_y = 0.0f;  // positive up
  float left_trigger = 0.0f;
  float right_trigger = 0.0f;
};

struct VirtualPad {
  SDL_JoystickID id = 0;
  SDL_Joystick* joystick = nullptr;
};

std::mutex g_mutex;
PadState g_pads[kSlotCount];
VirtualPad g_virtual[kSlotCount];
bool g_dirty[kSlotCount] = {false, false, false, false};

bool ValidSlot(int32_t slot) { return slot >= 0 && slot < kSlotCount; }

int16_t StickAxis(float v) {
  v = std::clamp(v, -1.0f, 1.0f);
  return static_cast<int16_t>(std::lround(v * 32767.0f));
}

// SDL virtual gamepad trigger axes rest at SDL_JOYSTICK_AXIS_MIN (-32768) and
// the virtual mapping rescales -32768..32767 to the gamepad's 0..32767, so
// map 0..1 onto the full raw axis range.
int16_t TriggerAxis(float v) {
  v = std::clamp(v, 0.0f, 1.0f);
  return static_cast<int16_t>(std::lround(v * 65535.0f - 32768.0f));
}

int VirtualButtonFor(int steam_button) {
  switch (steam_button) {
    case XENIOS_STEAM_BUTTON_SOUTH:
      return SDL_GAMEPAD_BUTTON_SOUTH;
    case XENIOS_STEAM_BUTTON_EAST:
      return SDL_GAMEPAD_BUTTON_EAST;
    case XENIOS_STEAM_BUTTON_WEST:
      return SDL_GAMEPAD_BUTTON_WEST;
    case XENIOS_STEAM_BUTTON_NORTH:
      return SDL_GAMEPAD_BUTTON_NORTH;
    case XENIOS_STEAM_BUTTON_LEFT_BUMPER:
      return SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    case XENIOS_STEAM_BUTTON_RIGHT_BUMPER:
      return SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    case XENIOS_STEAM_BUTTON_LEFT_STICK:
      return SDL_GAMEPAD_BUTTON_LEFT_STICK;
    case XENIOS_STEAM_BUTTON_RIGHT_STICK:
      return SDL_GAMEPAD_BUTTON_RIGHT_STICK;
    case XENIOS_STEAM_BUTTON_MENU:
      return SDL_GAMEPAD_BUTTON_START;
    case XENIOS_STEAM_BUTTON_VIEW:
      return SDL_GAMEPAD_BUTTON_BACK;
    case XENIOS_STEAM_BUTTON_GUIDE:
      return SDL_GAMEPAD_BUTTON_GUIDE;
    case XENIOS_STEAM_BUTTON_DPAD_UP:
      return SDL_GAMEPAD_BUTTON_DPAD_UP;
    case XENIOS_STEAM_BUTTON_DPAD_DOWN:
      return SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    case XENIOS_STEAM_BUTTON_DPAD_LEFT:
      return SDL_GAMEPAD_BUTTON_DPAD_LEFT;
    case XENIOS_STEAM_BUTTON_DPAD_RIGHT:
      return SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    default:
      return -1;  // quick access button: unused
  }
}

void DetachLocked(int slot) {
  VirtualPad& v = g_virtual[slot];
  if (v.joystick) {
    SDL_CloseJoystick(v.joystick);
  }
  if (v.id) {
    SDL_DetachVirtualJoystick(v.id);
    XELOGI("Steam Controller: detached virtual gamepad for slot {}", slot);
  }
  v = {};
}

bool AttachLocked(int slot) {
  SDL_VirtualJoystickDesc desc;
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.vendor_id = 0x28DE;
  desc.product_id = 0x1303;
  desc.nbuttons = kVirtualButtonCount;
  desc.naxes = kVirtualAxisCount;
  desc.button_mask = (1u << kVirtualButtonCount) - 1u;
  desc.axis_mask =
      (1u << SDL_GAMEPAD_AXIS_LEFTX) | (1u << SDL_GAMEPAD_AXIS_LEFTY) |
      (1u << SDL_GAMEPAD_AXIS_RIGHTX) | (1u << SDL_GAMEPAD_AXIS_RIGHTY) |
      (1u << SDL_GAMEPAD_AXIS_LEFT_TRIGGER) |
      (1u << SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
  desc.name = "Steam Controller";
  SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
  if (!id) {
    XELOGW("Steam Controller: SDL_AttachVirtualJoystick failed: {}",
           SDL_GetError());
    return false;
  }
  SDL_Joystick* joystick = SDL_OpenJoystick(id);
  if (!joystick) {
    XELOGW("Steam Controller: SDL_OpenJoystick failed: {}", SDL_GetError());
    SDL_DetachVirtualJoystick(id);
    return false;
  }
  g_virtual[slot].id = id;
  g_virtual[slot].joystick = joystick;
  XELOGI("Steam Controller: attached virtual gamepad for slot {} (id {})", slot,
         id);
  return true;
}

void ApplyLocked(int slot) {
  SDL_Joystick* js = g_virtual[slot].joystick;
  if (!js) {
    return;
  }
  const PadState& p = g_pads[slot];
  for (int b = 0; b <= XENIOS_STEAM_BUTTON_DPAD_RIGHT; ++b) {
    int vb = VirtualButtonFor(b);
    if (vb < 0) {
      continue;
    }
    SDL_SetJoystickVirtualButton(js, vb, (p.buttons & (1u << b)) != 0);
  }
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_LEFTX, StickAxis(p.left_x));
  // SDL's positive Y points down; the kit's positive Y points up.
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_LEFTY, StickAxis(-p.left_y));
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_RIGHTX, StickAxis(p.right_x));
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_RIGHTY,
                             StickAxis(-p.right_y));
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
                             TriggerAxis(p.left_trigger));
  SDL_SetJoystickVirtualAxis(js, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                             TriggerAxis(p.right_trigger));
}

}  // namespace

extern "C" {

void XeniosSteamControllerSetConnectedMask(int32_t mask) {
  std::lock_guard<std::mutex> lock(g_mutex);
  for (int slot = 0; slot < kSlotCount; ++slot) {
    bool connected = (mask & (1 << slot)) != 0;
    if (g_pads[slot].connected != connected) {
      g_pads[slot].connected = connected;
      if (!connected) {
        PadState cleared;
        g_pads[slot] = cleared;
      }
      g_dirty[slot] = true;
      XELOGI("Steam Controller: slot {} {}", slot,
             connected ? "connected" : "disconnected");
    }
  }
}

void XeniosSteamControllerSetButton(int32_t slot, int32_t button,
                                    int32_t pressed) {
  if (!ValidSlot(slot) || button < 0 || button > 31) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  if (pressed) {
    g_pads[slot].buttons |= (1u << button);
  } else {
    g_pads[slot].buttons &= ~(1u << button);
  }
  g_dirty[slot] = true;
}

void XeniosSteamControllerSetLeftStick(int32_t slot, float x, float y) {
  if (!ValidSlot(slot)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  g_pads[slot].left_x = x;
  g_pads[slot].left_y = y;
  g_dirty[slot] = true;
}

void XeniosSteamControllerSetRightStick(int32_t slot, float x, float y) {
  if (!ValidSlot(slot)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  g_pads[slot].right_x = x;
  g_pads[slot].right_y = y;
  g_dirty[slot] = true;
}

void XeniosSteamControllerSetTriggers(int32_t slot, float left, float right) {
  if (!ValidSlot(slot)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  g_pads[slot].left_trigger = left;
  g_pads[slot].right_trigger = right;
  g_dirty[slot] = true;
}

void XeniosSteamControllerPumpSDL(void) {
  if (!(SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  SDL_LockJoysticks();
  for (int slot = 0; slot < kSlotCount; ++slot) {
    if (g_pads[slot].connected && !g_virtual[slot].id) {
      if (AttachLocked(slot)) {
        g_dirty[slot] = true;
      }
    } else if (!g_pads[slot].connected && g_virtual[slot].id) {
      DetachLocked(slot);
    }
    if (g_dirty[slot]) {
      ApplyLocked(slot);
      g_dirty[slot] = false;
    }
  }
  SDL_UnlockJoysticks();
}

bool XeniosSteamControllerReadMenuState(uint16_t* buttons,
                                        uint8_t* left_trigger,
                                        uint8_t* right_trigger,
                                        int16_t* thumb_lx, int16_t* thumb_ly,
                                        int16_t* thumb_rx, int16_t* thumb_ry) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const PadState* pad = nullptr;
  for (int slot = 0; slot < kSlotCount; ++slot) {
    if (g_pads[slot].connected) {
      pad = &g_pads[slot];
      break;
    }
  }
  if (!pad) {
    return false;
  }
  using namespace xe::hid;
  uint16_t b = 0;
  auto set = [&](int steam_button, uint16_t mask) {
    if (pad->buttons & (1u << steam_button)) {
      b |= mask;
    }
  };
  set(XENIOS_STEAM_BUTTON_DPAD_UP, X_INPUT_GAMEPAD_DPAD_UP);
  set(XENIOS_STEAM_BUTTON_DPAD_DOWN, X_INPUT_GAMEPAD_DPAD_DOWN);
  set(XENIOS_STEAM_BUTTON_DPAD_LEFT, X_INPUT_GAMEPAD_DPAD_LEFT);
  set(XENIOS_STEAM_BUTTON_DPAD_RIGHT, X_INPUT_GAMEPAD_DPAD_RIGHT);
  set(XENIOS_STEAM_BUTTON_SOUTH, X_INPUT_GAMEPAD_A);
  set(XENIOS_STEAM_BUTTON_EAST, X_INPUT_GAMEPAD_B);
  set(XENIOS_STEAM_BUTTON_WEST, X_INPUT_GAMEPAD_X);
  set(XENIOS_STEAM_BUTTON_NORTH, X_INPUT_GAMEPAD_Y);
  set(XENIOS_STEAM_BUTTON_LEFT_BUMPER, X_INPUT_GAMEPAD_LEFT_SHOULDER);
  set(XENIOS_STEAM_BUTTON_RIGHT_BUMPER, X_INPUT_GAMEPAD_RIGHT_SHOULDER);
  set(XENIOS_STEAM_BUTTON_MENU, X_INPUT_GAMEPAD_START);
  set(XENIOS_STEAM_BUTTON_VIEW, X_INPUT_GAMEPAD_BACK);
  set(XENIOS_STEAM_BUTTON_LEFT_STICK, X_INPUT_GAMEPAD_LEFT_THUMB);
  set(XENIOS_STEAM_BUTTON_RIGHT_STICK, X_INPUT_GAMEPAD_RIGHT_THUMB);
  set(XENIOS_STEAM_BUTTON_GUIDE, X_INPUT_GAMEPAD_GUIDE);
  if (buttons) {
    *buttons = b;
  }
  if (left_trigger) {
    *left_trigger = static_cast<uint8_t>(
        std::lround(std::clamp(pad->left_trigger, 0.0f, 1.0f) * 255.0f));
  }
  if (right_trigger) {
    *right_trigger = static_cast<uint8_t>(
        std::lround(std::clamp(pad->right_trigger, 0.0f, 1.0f) * 255.0f));
  }
  if (thumb_lx) {
    *thumb_lx = StickAxis(pad->left_x);
  }
  if (thumb_ly) {
    *thumb_ly = StickAxis(pad->left_y);
  }
  if (thumb_rx) {
    *thumb_rx = StickAxis(pad->right_x);
  }
  if (thumb_ry) {
    *thumb_ry = StickAxis(pad->right_y);
  }
  return true;
}

}  // extern "C"

extern "C" void XeniosSteamControllerSDLStopped(void) {
  // Called by the SDL input thread after it shut the gamepad subsystem down:
  // the virtual joysticks no longer exist. Forget them so the next game
  // attaches fresh ones.
  std::lock_guard<std::mutex> lock(g_mutex);
  for (int slot = 0; slot < kSlotCount; ++slot) {
    g_virtual[slot] = {};
    g_dirty[slot] = true;
  }
}
