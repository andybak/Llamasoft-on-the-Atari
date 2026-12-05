#pragma once
#include <SDL3/SDL.h>
#include <cstdint>

namespace input {
inline uint8_t StScancode(SDL_Scancode k) {
  if (k >= SDL_SCANCODE_1 && k <= SDL_SCANCODE_9) return uint8_t(2 + (k - SDL_SCANCODE_1));
  if (k >= SDL_SCANCODE_F1 && k <= SDL_SCANCODE_F10) return uint8_t(0x3B + (k - SDL_SCANCODE_F1));
  switch (k) {
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_0: return 0x0B;
    case SDL_SCANCODE_MINUS: return 0x0C;
    case SDL_SCANCODE_EQUALS: return 0x0D;
    case SDL_SCANCODE_BACKSPACE: return 0x0E;
    case SDL_SCANCODE_TAB: return 0x0F;
    case SDL_SCANCODE_Q: return 0x10; case SDL_SCANCODE_W: return 0x11; case SDL_SCANCODE_E: return 0x12;
    case SDL_SCANCODE_R: return 0x13; case SDL_SCANCODE_T: return 0x14; case SDL_SCANCODE_Y: return 0x15;
    case SDL_SCANCODE_U: return 0x16; case SDL_SCANCODE_I: return 0x17; case SDL_SCANCODE_O: return 0x18;
    case SDL_SCANCODE_P: return 0x19;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1A;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
    case SDL_SCANCODE_RETURN: return 0x1C;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return 0x1D;
    case SDL_SCANCODE_A: return 0x1E; case SDL_SCANCODE_S: return 0x1F; case SDL_SCANCODE_D: return 0x20;
    case SDL_SCANCODE_F: return 0x21; case SDL_SCANCODE_G: return 0x22; case SDL_SCANCODE_H: return 0x23;
    case SDL_SCANCODE_J: return 0x24; case SDL_SCANCODE_K: return 0x25; case SDL_SCANCODE_L: return 0x26;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_LSHIFT: return 0x2A;
    case SDL_SCANCODE_BACKSLASH: return 0x2B;
    case SDL_SCANCODE_Z: return 0x2C; case SDL_SCANCODE_X: return 0x2D; case SDL_SCANCODE_C: return 0x2E;
    case SDL_SCANCODE_V: return 0x2F; case SDL_SCANCODE_B: return 0x30; case SDL_SCANCODE_N: return 0x31;
    case SDL_SCANCODE_M: return 0x32;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: return 0x35;
    case SDL_SCANCODE_RSHIFT: return 0x36;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return 0x38;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_CAPSLOCK: return 0x3A;
    case SDL_SCANCODE_HOME: return 0x47;
    case SDL_SCANCODE_UP: return 0x48;
    case SDL_SCANCODE_KP_MINUS: return 0x4A;
    case SDL_SCANCODE_LEFT: return 0x4B;
    case SDL_SCANCODE_RIGHT: return 0x4D;
    case SDL_SCANCODE_KP_PLUS: return 0x4E;
    case SDL_SCANCODE_DOWN: return 0x50;
    case SDL_SCANCODE_INSERT: return 0x52;
    case SDL_SCANCODE_DELETE: return 0x53;
    case SDL_SCANCODE_PAGEUP: return 0x62;    // Help
    case SDL_SCANCODE_PAGEDOWN: return 0x61;  // Undo
    case SDL_SCANCODE_NONUSBACKSLASH: return 0x60;
    case SDL_SCANCODE_KP_LEFTPAREN: return 0x63;
    case SDL_SCANCODE_KP_RIGHTPAREN: return 0x64;
    case SDL_SCANCODE_KP_DIVIDE: return 0x65;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x66;
    case SDL_SCANCODE_KP_7: return 0x67; case SDL_SCANCODE_KP_8: return 0x68; case SDL_SCANCODE_KP_9: return 0x69;
    case SDL_SCANCODE_KP_4: return 0x6A; case SDL_SCANCODE_KP_5: return 0x6B; case SDL_SCANCODE_KP_6: return 0x6C;
    case SDL_SCANCODE_KP_1: return 0x6D; case SDL_SCANCODE_KP_2: return 0x6E; case SDL_SCANCODE_KP_3: return 0x6F;
    case SDL_SCANCODE_KP_0: return 0x70;
    case SDL_SCANCODE_KP_PERIOD: return 0x71;
    case SDL_SCANCODE_KP_ENTER: return 0x72;
    default: return 0;
  }
}
// Remember the key chosen on press so releasing Option first still releases the keypad key.
class TripKeyboard {
 public:
  uint8_t Scancode(const SDL_KeyboardEvent& event) {
    const auto key = event.scancode;
    if (key < SDL_SCANCODE_UNKNOWN || key >= SDL_SCANCODE_COUNT) return 0;
    if (event.type == SDL_EVENT_KEY_UP) {
      const uint8_t code = pressed_[key];
      pressed_[key] = 0;
      return code;
    }
    uint8_t code = StScancode(key);
    if (event.mod & SDL_KMOD_ALT) {
      static constexpr uint8_t digits[] = {0x6D, 0x6E, 0x6F, 0x6A, 0x6B, 0x6C, 0x67, 0x68, 0x69};
      if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) code = digits[key - SDL_SCANCODE_1];
      if (key == SDL_SCANCODE_0) code = 0x70;
    }
    pressed_[key] = code;
    return code;
  }

 private:
  uint8_t pressed_[SDL_SCANCODE_COUNT] = {};
};
}  // namespace input
