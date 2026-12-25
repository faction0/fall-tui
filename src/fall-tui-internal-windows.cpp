#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
  #define NOMINMAX
#endif

#include "fall-tui-internal.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>
#include <windows.h>

namespace {
  std::mutex              inputGatheringMtx;
  std::vector<mouseInput> rawInputs {};
  std::vector<keyInput>   rawKeyInputs {};

  DWORD originalOutMode   = 0;
  DWORD originalInMode    = 0;
  UINT  originalOutCp     = 0;
  UINT  originalInCp      = 0;
  bool  hasSavedOutMode   = false;
  bool  hasSavedInMode    = false;
  bool  hasSavedCodePages = false;

  constexpr DWORD POLL_TIMEOUT_MS   = 50;
  constexpr DWORD MAX_INPUT_RECORDS = 64;

  uint8_t ClampCoord(SHORT value) {
    const int32_t oneBased = static_cast<int32_t>(value) + 1;
    const int32_t clamped  = std::max(int32_t {1}, std::min(int32_t {255}, oneBased));
    return static_cast<uint8_t>(clamped);
  }
}  // namespace

void ifat::SoftPrint(std::string s) {
  std::cout << s;
}

void ifat::Print(std::string s) {
  std::cout << s;
  std::cout.flush();
}

void ifat::CookTerminal() {
  const HANDLE handleOut = GetStdHandle(STD_OUTPUT_HANDLE);
  if (handleOut != INVALID_HANDLE_VALUE && handleOut != nullptr) {
    DWORD outMode = 0;
    if (GetConsoleMode(handleOut, &outMode)) {
      originalOutMode = outMode;
      hasSavedOutMode = true;
      outMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
      SetConsoleMode(handleOut, outMode);
    }
  }

  const HANDLE handleIn = GetStdHandle(STD_INPUT_HANDLE);
  if (handleIn != INVALID_HANDLE_VALUE && handleIn != nullptr) {
    DWORD inMode = 0;
    if (GetConsoleMode(handleIn, &inMode)) {
      originalInMode = inMode;
      hasSavedInMode = true;
      inMode |= ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT;
      inMode &=
        ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_QUICK_EDIT_MODE | ENABLE_VIRTUAL_TERMINAL_INPUT);
      SetConsoleMode(handleIn, inMode);
    }
  }

  originalOutCp     = GetConsoleOutputCP();
  originalInCp      = GetConsoleCP();
  hasSavedCodePages = true;
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);
}

void ifat::UncookTerminal() {
  const HANDLE handleOut = GetStdHandle(STD_OUTPUT_HANDLE);
  if (hasSavedOutMode && handleOut != INVALID_HANDLE_VALUE && handleOut != nullptr) {
    SetConsoleMode(handleOut, originalOutMode);
    hasSavedOutMode = false;
  }

  const HANDLE handleIn = GetStdHandle(STD_INPUT_HANDLE);
  if (hasSavedInMode && handleIn != INVALID_HANDLE_VALUE && handleIn != nullptr) {
    SetConsoleMode(handleIn, originalInMode);
    hasSavedInMode = false;
  }

  if (hasSavedCodePages) {
    if (originalOutCp != 0)
      SetConsoleOutputCP(originalOutCp);
    if (originalInCp != 0)
      SetConsoleCP(originalInCp);
    hasSavedCodePages = false;
  }
}

std::array<uint32_t, 2> ifat::GetTerminalSize() {
  std::array<uint32_t, 2> result {0, 0};
  const HANDLE            handleOut = GetStdHandle(STD_OUTPUT_HANDLE);
  if (handleOut == INVALID_HANDLE_VALUE || handleOut == nullptr)
    return result;

  CONSOLE_SCREEN_BUFFER_INFO csbi {};
  if (GetConsoleScreenBufferInfo(handleOut, &csbi)) {
    const int32_t cols =
      static_cast<int32_t>(csbi.srWindow.Right) - static_cast<int32_t>(csbi.srWindow.Left) + 1;
    const int32_t rows =
      static_cast<int32_t>(csbi.srWindow.Bottom) - static_cast<int32_t>(csbi.srWindow.Top) + 1;
    result.at(0) = cols > 0 ? static_cast<uint32_t>(cols) : 0;
    result.at(1) = rows > 0 ? static_cast<uint32_t>(rows) : 0;
  }

  return result;
}

void ifat::InputsThreadFunc() {
  const HANDLE handleIn = GetStdHandle(STD_INPUT_HANDLE);
  if (handleIn == INVALID_HANDLE_VALUE || handleIn == nullptr)
    return;

  DWORD prevButtonState = 0;

  while (!StopSignaled()) {
    const DWORD WAITRES = WaitForSingleObject(handleIn, POLL_TIMEOUT_MS);
    if (WAITRES == WAIT_TIMEOUT)
      continue;
    if (WAITRES != WAIT_OBJECT_0)
      break;

    INPUT_RECORD records[MAX_INPUT_RECORDS];
    DWORD        numRead = 0;
    if (!ReadConsoleInputW(handleIn, records, MAX_INPUT_RECORDS, &numRead))
      break;

    for (DWORD i = 0; i < numRead; ++i) {
      if (records[i].EventType == KEY_EVENT) {
        const KEY_EVENT_RECORD &KE = records[i].Event.KeyEvent;
        if (!KE.bKeyDown)
          continue;

        keyInput ki {};
        switch (KE.wVirtualKeyCode) {
          case VK_BACK   : ki.action = KeyAction_BACKSPACE; break;
          case VK_DELETE : ki.action = KeyAction_DELETE; break;
          case VK_LEFT   : ki.action = KeyAction_LEFT; break;
          case VK_RIGHT  : ki.action = KeyAction_RIGHT; break;
          case VK_UP     : ki.action = KeyAction_UP; break;
          case VK_DOWN   : ki.action = KeyAction_DOWN; break;
          default        : {
            const WCHAR wc = KE.uChar.UnicodeChar;
            if (wc >= 32 && wc <= 126) {
              ki.action = KeyAction_CHAR;
              ki.ch     = static_cast<char>(wc);
            }
            break;
          }
        }

        if (ki.action != KeyAction_NONE) {
          std::lock_guard<std::mutex> lock(inputGatheringMtx);
          rawKeyInputs.push_back(ki);
        }
        continue;
      }

      if (records[i].EventType != MOUSE_EVENT)
        continue;

      const MOUSE_EVENT_RECORD &mRec        = records[i].Event.MouseEvent;
      const uint8_t             x         = ClampCoord(mRec.dwMousePosition.X);
      const uint8_t             y         = ClampCoord(mRec.dwMousePosition.Y);
      const DWORD               currentState = mRec.dwButtonState;

      MouseAction action = MouseAction_NONE;

      if (mRec.dwEventFlags == 0) {
        if ((currentState & FROM_LEFT_1ST_BUTTON_PRESSED) && !(prevButtonState & FROM_LEFT_1ST_BUTTON_PRESSED)) {
          action = MouseAction_LEFTPRESS;
        } else if ((currentState & FROM_LEFT_2ND_BUTTON_PRESSED) &&
                   !(prevButtonState & FROM_LEFT_2ND_BUTTON_PRESSED)) {
          action = MouseAction_MIDDLEPRESS;
        } else if ((currentState & RIGHTMOST_BUTTON_PRESSED) && !(prevButtonState & RIGHTMOST_BUTTON_PRESSED)) {
          action = MouseAction_RIGHTPRESS;
        } else if ((prevButtonState & (FROM_LEFT_1ST_BUTTON_PRESSED | FROM_LEFT_2ND_BUTTON_PRESSED |
                                       RIGHTMOST_BUTTON_PRESSED)) &&
                   !(currentState & (FROM_LEFT_1ST_BUTTON_PRESSED | FROM_LEFT_2ND_BUTTON_PRESSED |
                                  RIGHTMOST_BUTTON_PRESSED))) {
          action = MouseAction_RELEASE;
        }
        prevButtonState = currentState;
      } else if (mRec.dwEventFlags == MOUSE_MOVED) {
        if (currentState & FROM_LEFT_1ST_BUTTON_PRESSED) {
          action = MouseAction_LEFTDRAG;
        } else if (currentState & FROM_LEFT_2ND_BUTTON_PRESSED) {
          action = MouseAction_MIDDLEDRAG;
        } else if (currentState & RIGHTMOST_BUTTON_PRESSED) {
          action = MouseAction_RIGHTDRAG;
        } else {
          action = MouseAction_NONE;
        }
        prevButtonState = currentState;
      } else if (mRec.dwEventFlags == MOUSE_WHEELED) {
        const SHORT delta = static_cast<SHORT>(HIWORD(currentState));
        if (delta > 0) {
          action = MouseAction_SCROLLUP;
        } else if (delta < 0) {
          action = MouseAction_SCROLLDOWN;
        }
      }

      if (action != MouseAction_NONE) {
        std::lock_guard<std::mutex> lock(inputGatheringMtx);
        rawInputs.push_back({x, y, action});
      }
    }
  }
}

std::vector<mouseInput> ifat::GetInputs() {
  std::lock_guard<std::mutex> lock(inputGatheringMtx);
  const auto                  raw = rawInputs;
  rawInputs.clear();
  return raw;
}

std::vector<keyInput> ifat::GetKeyInputs() {
  std::lock_guard<std::mutex> lock(inputGatheringMtx);
  const auto                  raw = rawKeyInputs;
  rawKeyInputs.clear();
  return raw;
}