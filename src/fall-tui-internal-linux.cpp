#include "fall-tui-internal.hpp"
#include <chrono>
#include <iostream>
#include <mutex>
#include <poll.h>
#include <string>
#include <unistd.h>
#include <vector>

std::mutex inputGatheringMtx;

std::vector<mouseInput> rawInputs    = std::vector<mouseInput> {};
std::vector<keyInput>   rawKeyInputs = std::vector<keyInput> {};

void ifat::SoftPrint(std::string s) {
  std::cout << s;
}

void ifat::Print(std::string s) {
  std::cout << s;
  std::cout.flush();
}

#include <sys/ioctl.h>
#include <termios.h>

struct termios UncookedTermios;

void ifat::CookTerminal() {
  tcgetattr(0, &UncookedTermios);

  auto t    = UncookedTermios;
  t.c_lflag = t.c_lflag ^ ICANON;
  t.c_lflag = t.c_lflag ^ ECHO;
  tcsetattr(0, 0, &t);
}

void ifat::UncookTerminal() {
  tcsetattr(0, TCSANOW, &UncookedTermios);
}

std::array<uint32_t, 2> ifat::GetTerminalSize() {
  struct winsize terminalSize;
  ioctl(1, TIOCGWINSZ, &terminalSize);
  auto r = std::array<uint32_t, 2>();

  r.at(0) = terminalSize.ws_col;
  r.at(1) = terminalSize.ws_row;

  return r;
}

void ifat::InputsThreadFunc() {
  char input = 0;

  struct pollfd pfd = {STDIN_FILENO, POLLIN, 0};

  while (!StopSignaled()) {
    int32_t poll_res = poll(&pfd, 1, 50);

    if (poll_res == 0)
      continue;

    if (poll_res < 0)  // possible error or signal interruption
      break;

    if (read(STDIN_FILENO, &input, 1) != 1)
      continue;

    // escape sequence check
    if (input == 27) {
      if (poll(&pfd, 1, 5) <= 0)
        continue;

      char bracket = 0;
      if (read(STDIN_FILENO, &bracket, 1) != 1 || bracket != '[')
        continue;

      char code = 0;
      if (read(STDIN_FILENO, &code, 1) != 1)
        continue;

      if (code == 'M') {
        // mouse report
        char seq[3];
        if (read(STDIN_FILENO, &seq[0], 1) != 1)
          continue;
        if (read(STDIN_FILENO, &seq[1], 1) != 1)
          continue;
        if (read(STDIN_FILENO, &seq[2], 1) != 1)
          continue;

        MouseAction action;
        switch (seq[0]) {
          case 32 : action = MouseAction_LEFTPRESS; break;
          case 33 : action = MouseAction_MIDDLEPRESS; break;
          case 34 : action = MouseAction_RIGHTPRESS; break;
          case 35 : action = MouseAction_RELEASE; break;

          case 64 : action = MouseAction_LEFTDRAG; break;
          case 65 : action = MouseAction_MIDDLEDRAG; break;
          case 66 : action = MouseAction_RIGHTDRAG; break;
          case 67 : action = MouseAction_NONE; break;

          case 96 : action = MouseAction_SCROLLUP; break;
          case 97 : action = MouseAction_SCROLLDOWN; break;
          default : action = MouseAction_NONE; break;
        }

        unsigned char x = seq[1] - 32;
        unsigned char y = seq[2] - 32;

        std::lock_guard<std::mutex> lock(inputGatheringMtx);
        rawInputs.push_back({x, y, action});
        continue;
      }

      keyInput ki {};
      switch (code) {
        case 'A' : ki.action = KeyAction_UP; break;
        case 'B' : ki.action = KeyAction_DOWN; break;
        case 'C' : ki.action = KeyAction_RIGHT; break;
        case 'D' : ki.action = KeyAction_LEFT; break;
        case '3' : {
          char tilde = 0;
          if (read(STDIN_FILENO, &tilde, 1) == 1 && tilde == '~')
            ki.action = KeyAction_DELETE;
          break;
        }
        default : break;
      }

      if (ki.action != KeyAction_NONE) {
        std::lock_guard<std::mutex> lock(inputGatheringMtx);
        rawKeyInputs.push_back(ki);
      }
      continue;
    }

    if (input == 127 || input == 8) {
      std::lock_guard<std::mutex> lock(inputGatheringMtx);
      rawKeyInputs.push_back({KeyAction_BACKSPACE, 0});
    } else if (input >= 32 && input <= 126) {
      std::lock_guard<std::mutex> lock(inputGatheringMtx);
      rawKeyInputs.push_back({KeyAction_CHAR, input});
    }
  }
}

std::vector<mouseInput> ifat::GetInputs() {
  std::lock_guard<std::mutex> lock(inputGatheringMtx);
  const auto                  r = rawInputs;
  rawInputs.clear();
  return r;
}

std::vector<keyInput> ifat::GetKeyInputs() {
  std::lock_guard<std::mutex> lock(inputGatheringMtx);
  const auto                  r = rawKeyInputs;
  rawKeyInputs.clear();
  return r;
}