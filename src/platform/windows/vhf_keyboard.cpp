/**
 * @file src/platform/windows/vhf_keyboard.cpp
 * @brief Submit normalized Moonlight key transitions to the Vibeshine VHF driver.
 */
// standard includes
#include <array>

// lib includes
#include <libvirtualgamepad/client.h>

// local includes
#include "vhf_keyboard.h"

namespace platf::virtualhid {
  namespace {
    /** @brief Own one VHF child until input refresh or shutdown. */
    struct keyboard_device final: vhf_keyboard {
      lvg::client client;  ///< Private driver connection.
      bool opened = false;  ///< Only close a successfully acquired child.

      /** @brief Drain neutral reports before releasing the handle. */
      ~keyboard_device() override {
        if (!opened) {
          return;
        }
        for (int attempt = 0; attempt < 50; ++attempt) {
          const auto result = client.close_keyboard_mouse();
          if (!result) {
            return;
          }
          if (result != ERROR_BUSY) {
            break;
          }
          Sleep(2);
        }
        (void) client.abort_keyboard_mouse();
      }

      /** @brief Retry only queue pressure, which rejects before mutation. */
      bool submit(std::uint16_t usage, bool pressed) override {
        auto request = lvg::km::request<lvg::km::keyboard_request>();
        request.usage = usage;
        request.pressed = pressed;
        for (int attempt = 0; attempt < 5; ++attempt) {
          const auto result = client.submit_keyboard_mouse(request);
          if (result != ERROR_BUSY) {
            return result == ERROR_SUCCESS;
          }
          Sleep(1);
        }
        return false;
      }
    };
  }  // namespace

  std::shared_ptr<vhf_keyboard> open_vhf_keyboard() {
    auto device = std::make_shared<keyboard_device>();
    lvg::km::query_response info {};
    if (device->client.connect() || device->client.query_keyboard_mouse(&info) || !(info.capabilities & lvg::km::keyboard) || device->client.open_keyboard_mouse()) {
      return {};
    }
    device->opened = true;
    return device;
  }

  std::uint16_t keyboard_usage(std::uint16_t key, bool extended) {
    if (key >= 'A' && key <= 'Z') {
      return 4 + key - 'A';
    }
    if (key >= '1' && key <= '9') {
      return 0x1e + key - '1';
    }
    if (key >= VK_F1 && key <= VK_F12) {
      return 0x3a + key - VK_F1;
    }
    if (key >= VK_F13 && key <= VK_F24) {
      return 0x68 + key - VK_F13;
    }
    if (key >= VK_NUMPAD1 && key <= VK_NUMPAD9) {
      return 0x59 + key - VK_NUMPAD1;
    }
    switch (key) {
      case VK_RETURN:
        return extended ? 0x58 : 0x28;
      case VK_CONTROL:
        return extended ? 0xe4 : 0xe0;
      case VK_MENU:
        return extended ? 0xe6 : 0xe2;
      default:
        break;
    }
    static constexpr auto usages = [] {
      std::array<std::uint8_t, 256> table {};
      table['0'] = 0x27;
      table[VK_ESCAPE] = 0x29;
      table[VK_BACK] = 0x2a;
      table[VK_TAB] = 0x2b;
      table[VK_SPACE] = 0x2c;
      table[VK_OEM_MINUS] = 0x2d;
      table[VK_OEM_PLUS] = 0x2e;
      table[VK_OEM_4] = 0x2f;
      table[VK_OEM_6] = 0x30;
      table[VK_OEM_5] = 0x31;
      table[VK_OEM_1] = 0x33;
      table[VK_OEM_7] = 0x34;
      table[VK_OEM_3] = 0x35;
      table[VK_OEM_COMMA] = 0x36;
      table[VK_OEM_PERIOD] = 0x37;
      table[VK_OEM_2] = 0x38;
      table[VK_CAPITAL] = 0x39;
      table[VK_SNAPSHOT] = 0x46;
      table[VK_SCROLL] = 0x47;
      table[VK_PAUSE] = 0x48;
      table[VK_INSERT] = 0x49;
      table[VK_HOME] = 0x4a;
      table[VK_PRIOR] = 0x4b;
      table[VK_DELETE] = 0x4c;
      table[VK_END] = 0x4d;
      table[VK_NEXT] = 0x4e;
      table[VK_RIGHT] = 0x4f;
      table[VK_LEFT] = 0x50;
      table[VK_DOWN] = 0x51;
      table[VK_UP] = 0x52;
      table[VK_NUMLOCK] = 0x53;
      table[VK_DIVIDE] = 0x54;
      table[VK_MULTIPLY] = 0x55;
      table[VK_SUBTRACT] = 0x56;
      table[VK_ADD] = 0x57;
      table[VK_NUMPAD0] = 0x62;
      table[VK_DECIMAL] = 0x63;
      table[VK_OEM_102] = 0x64;
      table[VK_APPS] = 0x65;
      table[VK_LCONTROL] = 0xe0;
      table[VK_SHIFT] = table[VK_LSHIFT] = 0xe1;
      table[VK_LMENU] = 0xe2;
      table[VK_LWIN] = 0xe3;
      table[VK_RCONTROL] = 0xe4;
      table[VK_RSHIFT] = 0xe5;
      table[VK_RMENU] = 0xe6;
      table[VK_RWIN] = 0xe7;
      return table;
    }();
    return key < usages.size() ? usages[key] : 0;
  }
}  // namespace platf::virtualhid
