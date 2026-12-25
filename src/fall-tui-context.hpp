#ifndef FALL_TUI_CONTEXT_HPP
#define FALL_TUI_CONTEXT_HPP

#include "fall-tui-internal.hpp"
#include "fall-tui.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct WidgetBase;

constexpr int32_t  SCROLL_STEP = 1;
constexpr uint32_t ROOT_WIN_ID = 0xffffffffu;

enum Charstyle_ : uint8_t { Charstyle_Normal = 0 };

namespace Charset {
  constexpr std::array<std::string_view, 1> SETS = {
    "\xE2\x94\x80\xE2\x94\x82\xE2\x94\x8C\xE2\x94\x90\xE2\x94\x94\xE2\x94\x98"
    "\xE2\x94\x9C\xE2\x94\xA4\xE2\x94\xAC\xE2\x94\xB4\xE2\x94\xBC"};

  namespace Indexes {
    constexpr uint8_t H = 0, V = 3, TL = 6, TR = 9, BL = 12, BR = 15, VR = 18, VL = 21, HB = 24, HT = 27,
                      A = 30;
  }
};  // namespace Charset

// Per-window state that has to survive between frames: where the window was
// last drawn, its current size, whether its title bar or borders are being
// dragged, and its scroll offset / measured content dimensions.
struct WindowState {
  bool placed       = false;
  bool hasSize      = false;
  bool dragging     = false;
  bool resizing     = false;
  bool resizeTop    = false;
  bool scrolling    = false;
  bool resizeLeft   = false;
  bool resizeRight  = false;
  bool resizeBottom = false;

  int32_t grabDX         = 0;
  int32_t grabDY         = 0;
  int32_t resizeStartCol = 0;
  int32_t resizeStartRow = 0;

  uint32_t contentH = 0;
  uint32_t contentW = 0;

  int32_t scrollX = 0;
  int32_t scrollY = 0;

  fat::Position pos;
  fat::Size     size            = {0, 0};
  fat::Size     requestedSize   = {0, 0};
  fat::Position resizeStartPos  = {0, 0};
  fat::Size     resizeStartSize = {0, 0};
};

// Per-table state that survives across frames: user-resized column widths and
// row heights, last rendered layout for divider hit-testing, and active drag state.
struct TableState {
  bool hasLayout    = false;
  bool resizingCol  = false;
  bool resizingRow  = false;
  bool rowsNoResize = false;

  uint32_t cols            = 0;
  uint32_t rows            = 0;
  uint32_t totalH          = 0;
  uint32_t totalW          = 0;
  uint32_t resizeIndex     = 0;
  uint32_t resizeStartSize = 0;

  int32_t lastScreenX      = 0;
  int32_t lastScreenY      = 0;
  int32_t resizeStartMouse = 0;

  fat::Position origin = {0, 0};

  std::vector<uint32_t> colWidths;
  std::vector<uint32_t> rowHeights;
  std::vector<bool>     colNoResize;
  std::vector<bool>     colUserResized;
  std::vector<bool>     rowUserResized;
};

namespace Frame {
  extern fat::Size lastSize;
  extern fat::Size size;

  extern fat::Cursor cur;

  // Widgets are clipped to this rectangle. It covers the whole frame unless a
  // window is open, in which case it is the window interior.
  extern fat::Area clip;

  extern std::map<uint32_t, WindowState> windows;
  extern std::map<uint32_t, TableState>  tables;
  extern uint32_t                        activeWindowID;

  extern std::map<uint32_t, std::unique_ptr<WidgetBase>> oldWidgets;
  extern std::map<uint32_t, std::unique_ptr<WidgetBase>> widgets;

  extern std::vector<mouseInput> inputs;
  extern std::vector<keyInput>   keyInputs;

  extern std::chrono::steady_clock::time_point beginPoint;

  extern uint32_t activeWidgetID;
  extern bool     pressedWidgetActive;
  extern uint32_t pressedWidgetIID;

  extern bool     hasFocusedTextInput;
  extern uint32_t focusedTextInputID;

  extern bool slCalled;      // SameLine() was called for the next widget
  extern bool slCalledLast;  // the previous widget was placed on a same-line chain

  extern fat::Cursor slCur;     // where the next widget lands if SameLine() is pending
  extern fat::Cursor slCurRev;  // regular cursor to restore once the chain ends
}  // namespace Frame

extern uint32_t currentWidgetIID;
extern uint32_t lastWidgetIID;

extern uint32_t currentWidgetUID;
extern uint32_t lastWidgetUID;

void     AddToFrame(std::unique_ptr<WidgetBase> w);
void     RouteFrameInputs();
void     PushRootWindow();
void     PopAllWindows();
uint32_t CurrentWindowID();

// planning ahead because I don't feel like redoing this in the future.
// the future is now and this paid off.
std::array<size_t, 2>
  StringSizes(const std::string_view &sv, const uint32_t maxChars = 0, const uint32_t maxBytes = 0);
std::array<size_t, 2> NextGrapheme(const std::string_view &sv);

#endif