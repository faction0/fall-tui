#ifndef FALL_TUI_INTERNAL_HPP
#define FALL_TUI_INTERNAL_HPP

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

constexpr const char* VT_SCR_ALT_E = "\033[?1049h";
constexpr const char* VT_SCR_ALT_D = "\033[?1049l";

constexpr const char* VT_SCR_CLEAR = "\033[2J";

constexpr const char* VT_SCR_FREEZE_E = "\023";
constexpr const char* VT_SCR_FREEZE_D = "\021";

constexpr const char* VT_CUR_INVIS_E = "\033[?25l";
constexpr const char* VT_CUR_INVIS_D = "\033[?25h";

constexpr const char* VT_MOUSE_REPORT_E = "\033[?1003h";
constexpr const char* VT_MOUSE_REPORT_D = "\033[?1003l";

extern std::string VT_CUR_COL(uint32_t x);
extern std::string VT_CUR_ROW(uint32_t y);
extern std::string VT_CUR_POS(uint32_t x, uint32_t y);

extern std::string VT_ERASE_RIGHT(uint32_t n);
extern std::string VT_CUR_MOVE_RIGHT(uint32_t n);
extern std::string VT_SCROLL_WIN_DOWN(uint32_t n);

enum MouseAction : uint8_t {
  MouseAction_NONE = 0,

  MouseAction_LEFTPRESS   = 1,
  MouseAction_MIDDLEPRESS = 2,
  MouseAction_RIGHTPRESS  = 3,

  MouseAction_LEFTDRAG   = 4,
  MouseAction_MIDDLEDRAG = 5,
  MouseAction_RIGHTDRAG  = 6,

  MouseAction_SCROLLUP   = 7,
  MouseAction_SCROLLDOWN = 8,

  MouseAction_RELEASE = 9
};

struct mouseInput {
  uint8_t     col;
  uint8_t     row;
  MouseAction action;
};

enum KeyAction : uint8_t {
  KeyAction_NONE      = 0,
  KeyAction_CHAR      = 1,
  KeyAction_BACKSPACE = 2,
  KeyAction_DELETE    = 3,
  KeyAction_LEFT      = 4,
  KeyAction_RIGHT     = 5,
  KeyAction_UP        = 6,
  KeyAction_DOWN      = 7
};

struct keyInput {
  KeyAction action = KeyAction_NONE;
  char      ch     = 0;
};

int32_t  CHRONOELAPSEDMS(std::chrono::steady_clock::time_point TP);
int32_t  CHRONOELAPSEDMICRO(std::chrono::steady_clock::time_point TP);
uint32_t MulDivRound(uint32_t a, uint32_t b, uint32_t divisor);
uint32_t SaturatingAdd32(uint32_t a, uint32_t b);
int32_t  ClampToInt32(uint32_t value);
int32_t  SignedDifference32(uint32_t a, uint32_t b);
int32_t  SaturatingAddInt32(int32_t a, int32_t b);
int32_t  SaturatingSubtractInt32(int32_t a, int32_t b);

// platform dependant functions go here
namespace ifat {
  extern std::vector<mouseInput> GetInputs();
  extern std::vector<keyInput>   GetKeyInputs();

  extern void                    InputsThreadFunc();
  extern void                    CookTerminal();
  extern void                    UncookTerminal();
  extern void                    SoftPrint(std::string s);
  extern void                    Print(std::string s);
  extern bool                    StopSignaled();
  extern std::array<uint32_t, 2> GetTerminalSize();
}  // namespace ifat

#endif