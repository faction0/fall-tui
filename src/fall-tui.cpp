#include "fall-tui.hpp"
#include "fall-tui-context.hpp"
#include "widgets/widgets.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>

std::atomic<bool> _StopSignaled {false};

std::thread InputsThread;

namespace Frame {
  bool slCalled            = false;
  bool slCalledLast        = false;
  bool hasFocusedTextInput = false;
  bool pressedWidgetActive = false;

  uint32_t activeWidgetID     = 0;
  uint32_t activeWindowID     = 0;
  uint32_t pressedWidgetIID   = 0;
  uint32_t focusedTextInputID = 0;

  fat::Cursor cur;
  fat::Cursor slCur;
  fat::Cursor slCurRev;

  fat::Size size;
  fat::Size lastSize;

  fat::Area clip;

  std::chrono::steady_clock::time_point beginPoint;

  std::vector<mouseInput> inputs;
  std::vector<keyInput>   keyInputs;

  // Default clip is empty (w=0); Placement falls back to Frame::size when clip
  // has zero area. Begin() sets the real clip.

  std::map<uint32_t, TableState>  tables;
  std::map<uint32_t, WindowState> windows;

  std::map<uint32_t, std::unique_ptr<WidgetBase>> widgets;
  std::map<uint32_t, std::unique_ptr<WidgetBase>> oldWidgets;
}  // namespace Frame

uint32_t lastWidgetIID    = 0;
uint32_t currentWidgetIID = 0;

uint32_t lastWidgetUID    = 0;
uint32_t currentWidgetUID = 0;

namespace {
  struct WidgetMeta {
    bool inWindow  = false;
    bool isWindow  = false;
    bool isOverlay = false;

    uint32_t  windowId = 0;
    fat::Area clip;
  };

  bool hasOldRootScrollbar = false;

  std::map<uint32_t, WidgetMeta> widgetMeta;
  std::map<uint32_t, WidgetMeta> oldWidgetMeta;

  // Bottom-to-top floating window draw order (excludes the root window).
  std::vector<uint32_t> windowOrder;
  std::vector<uint32_t> oldWindowOrder;

  fat::Area   oldRootScrollbarArea = {0, 0, 0, 0};
  std::string oldRootScrollbarStr;

  constexpr const char* ROOT_SCROLL_TRACK = "\xE2\x96\x91";
  constexpr const char* ROOT_SCROLL_THUMB = "\xE2\x96\x88";

  // Active window stack. Begin() pushes the implicit borderless root window;
  // BeginWindow() pushes floating windows on top of it.
  struct OpenWindow {
    bool isRoot            = false;
    bool hasWidget         = false;
    bool savedSlCalled     = false;
    bool savedSlCalledLast = false;

    uint32_t id          = 0;
    uint32_t contentMaxX = 0;
    uint32_t contentMaxY = 0;

    int32_t scrollX = 0;
    int32_t scrollY = 0;

    fat::Cursor savedCursor;
    fat::Cursor savedSlCur;
    fat::Cursor savedSlCurRev;

    fat::Area viewport;
    fat::Area savedClip;
  };

  constexpr uint32_t DEFAULT_COL_W = 10;
  constexpr uint32_t DEFAULT_ROW_H = 1;

  struct OpenTable {
    bool savedChained      = false;
    bool savedSlCalled     = false;
    bool savedSlCalledLast = false;

    uint32_t id      = 0;
    uint32_t cols    = 0;
    uint32_t rows    = 0;
    uint32_t gridIID = 0;

    uint32_t curCol = std::numeric_limits<uint32_t>::max();
    uint32_t curRow = std::numeric_limits<uint32_t>::max();

    fat::Position   origin        = {0, 0};
    fat::Cursor     savedCur      = {0, 0};
    fat::Cursor     savedSlCur    = {0, 0};
    fat::Cursor     savedSlCurRev = {0, 0};
    fat::Area       savedClip     = {0, 0, 0, 0};
    fat::Properties props         = {};
  };

  std::vector<OpenTable>  tableStack;
  std::vector<OpenWindow> windowStack;

  OpenWindow* CurrentWindow() {
    return windowStack.empty() ? nullptr : &windowStack.back();
  }

  fat::Area IntersectArea(const fat::Area &a, const fat::Area &b) {
    const uint32_t top    = std::max(a.y, b.y);
    const uint32_t left   = std::max(a.x, b.x);
    const uint32_t right  = std::min(SaturatingAdd32(a.x, a.w), SaturatingAdd32(b.x, b.w));
    const uint32_t bottom = std::min(SaturatingAdd32(a.y, a.h), SaturatingAdd32(b.y, b.h));

    if (left >= right || top >= bottom)
      return {0, 0, std::max(1u, left), std::max(1u, top)};

    return {right - left, bottom - top, left, top};
  }

  bool InsideRect(const uint32_t x, const uint32_t y, const fat::Area &a) {
    return x >= a.x && x - a.x < a.w && y >= a.y && y - a.y < a.h;
  }

  void ClampScroll(WindowState &state, const fat::Area &viewport) {
    const int32_t maxX = ClampToInt32(state.contentW > viewport.w ? state.contentW - viewport.w : 0);
    const int32_t maxY = ClampToInt32(state.contentH > viewport.h ? state.contentH - viewport.h : 0);

    state.scrollX = std::clamp(state.scrollX, int32_t {0}, maxX);
    state.scrollY = std::clamp(state.scrollY, int32_t {0}, maxY);
  }

  void PushWindow(const uint32_t id, const fat::Area &viewport, const bool isRoot = false) {
    WindowState &state = Frame::windows[id];
    ClampScroll(state, viewport);

    OpenWindow win;
    win.id       = id;
    win.isRoot   = isRoot;
    win.viewport = viewport;
    win.scrollX  = state.scrollX;
    win.scrollY  = state.scrollY;

    win.savedClip         = Frame::clip;
    win.savedCursor       = Frame::cur;
    win.savedSlCalled     = Frame::slCalled;
    win.savedSlCalledLast = Frame::slCalledLast;
    win.savedSlCur        = Frame::slCur;
    win.savedSlCurRev     = Frame::slCurRev;

    windowStack.push_back(win);

    Frame::clip = viewport;

    Frame::cur = {viewport.x, viewport.y};

    Frame::slCalled     = false;
    Frame::slCalledLast = false;

    Frame::slCur    = {0, 0};
    Frame::slCurRev = {0, 0};
  }

  void PopWindow() {
    if (windowStack.empty())
      return;

    const OpenWindow win = windowStack.back();
    windowStack.pop_back();

    WindowState &state = Frame::windows[win.id];
    state.contentW     = win.contentMaxX;
    state.contentH     = win.contentMaxY;
    ClampScroll(state, win.viewport);

    Frame::clip = win.savedClip;

    Frame::cur = win.savedCursor;

    Frame::slCalled     = win.savedSlCalled;
    Frame::slCalledLast = win.savedSlCalledLast;

    Frame::slCur    = win.savedSlCur;
    Frame::slCurRev = win.savedSlCurRev;
  }

  void RegisterWindowOrder(uint32_t id) {
    if (std::find(windowOrder.begin(), windowOrder.end(), id) == windowOrder.end())
      windowOrder.push_back(id);
  }

  void RaiseWindow(uint32_t id) {
    const auto it = std::find(windowOrder.begin(), windowOrder.end(), id);
    if (it != windowOrder.end())
      windowOrder.erase(it);
    windowOrder.push_back(id);
  }

  bool TopMostWindowAt(uint32_t col, uint32_t row, uint32_t &outId) {
    if (Frame::oldWidgets.empty())
      return false;

    for (auto it = oldWindowOrder.rbegin(); it != oldWindowOrder.rend(); ++it) {
      const uint32_t winID = *it;
      for (const auto &[iid, meta] : oldWidgetMeta) {
        if (!meta.inWindow || !meta.isWindow || meta.windowId != winID)
          continue;
        const auto wit = Frame::oldWidgets.find(iid);
        if (wit != Frame::oldWidgets.end() && InsideRect(col, row, wit->second->a)) {
          outId = winID;
          return true;
        }
        break;
      }
    }

    return false;
  }

  bool TopMostOverlayAt(uint32_t col, uint32_t row, uint32_t &outIid) {
    for (auto mit = oldWidgetMeta.rbegin(); mit != oldWidgetMeta.rend(); ++mit) {
      if (!mit->second.isOverlay)
        continue;
      const auto wit = Frame::oldWidgets.find(mit->first);
      if (wit != Frame::oldWidgets.end() && InsideRect(col, row, wit->second->a)) {
        outIid = mit->first;
        return true;
      }
    }
    return false;
  }

  bool TopMostWidgetAt(uint32_t col, uint32_t row, uint32_t &outIid) {
    if (Frame::oldWidgets.empty())
      return false;

    // Overlay widgets (e.g. open dropdowns) render on top of everything else.
    if (TopMostOverlayAt(col, row, outIid))
      return true;

    // Check floating windows from top-most to bottom-most.
    for (auto it = oldWindowOrder.rbegin(); it != oldWindowOrder.rend(); ++it) {
      const uint32_t    winID     = *it;
      const WidgetBase* winWidget = nullptr;
      uint32_t          winIID    = 0;

      for (const auto &[iid, meta] : oldWidgetMeta) {
        if (meta.inWindow && meta.isWindow && meta.windowId == winID) {
          const auto wit = Frame::oldWidgets.find(iid);
          if (wit != Frame::oldWidgets.end()) {
            winWidget = wit->second.get();
            winIID    = iid;
          }
          break;
        }
      }

      if (!winWidget || !InsideRect(col, row, winWidget->a))
        continue;

      // Within the hit window, pick the last-drawn visible child widget at (col, row).
      for (auto mit = oldWidgetMeta.rbegin(); mit != oldWidgetMeta.rend(); ++mit) {
        const auto &meta = mit->second;
        if (!meta.inWindow || meta.isWindow || meta.windowId != winID)
          continue;
        if (meta.clip.w && meta.clip.h && !InsideRect(col, row, meta.clip))
          continue;
        const auto wit = Frame::oldWidgets.find(mit->first);
        if (wit != Frame::oldWidgets.end() && InsideRect(col, row, wit->second->a)) {
          outIid = mit->first;
          return true;
        }
      }

      // Empty interior or border of this window blocks everything underneath.
      outIid = winIID;
      return true;
    }

    // Not inside any floating window: pick the last-drawn root/non-window widget.
    for (auto it = Frame::oldWidgets.rbegin(); it != Frame::oldWidgets.rend(); ++it) {
      const auto mit = oldWidgetMeta.find(it->first);
      if (mit != oldWidgetMeta.end()) {
        const auto &meta = mit->second;
        if (meta.inWindow && (meta.isWindow || meta.windowId != ROOT_WIN_ID))
          continue;
        if (meta.clip.w && meta.clip.h && !InsideRect(col, row, meta.clip))
          continue;
      }
      if (InsideRect(col, row, it->second->a)) {
        outIid = it->first;
        return true;
      }
    }

    return false;
  }
}  // namespace

void AddToFrame(std::unique_ptr<WidgetBase> w) {
  const uint32_t    iid          = w->iid;
  const bool        IsOverlay    = w->overlay;
  const OpenWindow* win          = CurrentWindow();
  const fat::Area   fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
  const fat::Area   activeClip =
    !tableStack.empty()
      ? Frame::clip
      : (win ? win->viewport : ((Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip));

  Frame::widgets[iid] = std::move(w);
  widgetMeta[iid]     = {win != nullptr, false, IsOverlay, win ? win->id : 0, activeClip};
}

void RouteFrameInputs() {
  for (const auto &in : Frame::inputs) {
    if (in.col > Frame::size.w || in.row > Frame::size.h)
      continue;

    if (in.action == MouseAction_LEFTPRESS) {
      uint32_t hitWinId   = 0;
      uint32_t overlayIid = 0;
      if (!TopMostOverlayAt(in.col, in.row, overlayIid) && TopMostWindowAt(in.col, in.row, hitWinId))
        RaiseWindow(hitWinId);
    } else if (in.action == MouseAction_SCROLLUP || in.action == MouseAction_SCROLLDOWN) {
      uint32_t targetWinId = ROOT_WIN_ID;
      TopMostWindowAt(in.col, in.row, targetWinId);

      WindowState  &state = Frame::windows[targetWinId];
      const int32_t delta = (in.action == MouseAction_SCROLLDOWN) ? SCROLL_STEP : -SCROLL_STEP;
      state.scrollY += delta;
      if (state.scrollY < 0)
        state.scrollY = 0;
    }
  }
}

void PushRootWindow() {
  tableStack.clear();
  windowStack.clear();
  PushWindow(ROOT_WIN_ID, {Frame::size.w, Frame::size.h, 1, 1}, true);
}

void PopAllWindows() {
  tableStack.clear();
  while (!windowStack.empty()) PopWindow();
}

uint32_t CurrentWindowID() {
  return windowStack.empty() ? 0 : windowStack.back().id;
}

bool IsWidgetInputAllowed(uint32_t iid, const mouseInput &input) {
  if (Frame::oldWidgets.empty())
    return true;

  if (input.action != MouseAction_LEFTPRESS && input.action != MouseAction_RELEASE)
    return true;

  uint32_t topIID = 0;
  if (!TopMostWidgetAt(input.col, input.row, topIID))
    return true;

  return topIID == iid;
}

void fat::Begin() {
  Frame::beginPoint   = std::chrono::steady_clock::now();
  const auto termSize = ifat::GetTerminalSize();

  currentWidgetIID = 0;

  Frame::cur = {1, 1};

  Frame::slCalled     = false;
  Frame::slCalledLast = false;

  Frame::slCur    = {0, 0};
  Frame::slCurRev = {0, 0};

  Frame::lastSize = Frame::size;
  Frame::size     = {termSize.at(0), termSize.at(1)};

  // Default clip is the whole frame.
  Frame::clip = {Frame::size.w, Frame::size.h, 1, 1};

  widgetMeta.clear();

  Frame::inputs    = ifat::GetInputs();
  Frame::keyInputs = ifat::GetKeyInputs();

  RouteFrameInputs();
  PushRootWindow();

  ifat::Print(VT_SCR_FREEZE_E);
}

void fat::End() {
  std::string renderBuffer = "";

  if (Frame::lastSize.h != Frame::size.h || Frame::lastSize.w != Frame::size.w) {
    Frame::oldWidgets.clear();
    hasOldRootScrollbar = false;
    oldRootScrollbarStr.clear();
    ifat::Print(VT_SCR_CLEAR);
  }

  auto overlaps = [](const fat::Area &a, const fat::Area &b) {
    if (a.w == 0 || a.h == 0 || b.w == 0 || b.h == 0)
      return false;

    return a.x < SaturatingAdd32(b.x, b.w) && b.x < SaturatingAdd32(a.x, a.w) &&
           a.y < SaturatingAdd32(b.y, b.h) && b.y < SaturatingAdd32(a.y, a.h);
  };

  std::vector<fat::Area> dirty;

  // Clean traces of removed or updated widgets
  for (const auto &[id, o] : Frame::oldWidgets) {
    const auto n = Frame::widgets.find(id);

    if (n == Frame::widgets.end() || n->second->Different(o.get())) {
      for (uint32_t r = 0; r < o->a.h; r++)
        renderBuffer += VT_CUR_POS(o->a.x, o->a.y + r) + VT_ERASE_RIGHT(o->a.w);

      dirty.push_back(o->a);
    }
  }

  // Keep only floating windows drawn this frame in bottom-to-top order.
  std::vector<uint32_t> activeWindowOrder;
  for (uint32_t winId : windowOrder) {
    for (const auto &[id, meta] : widgetMeta) {
      if (meta.inWindow && meta.isWindow && meta.windowId == winId) {
        activeWindowOrder.push_back(winId);
        break;
      }
    }
  }
  windowOrder = activeWindowOrder;

  const uint32_t rootContentH      = (!windowStack.empty() && windowStack.front().isRoot)
                                       ? windowStack.front().contentMaxY
                                       : Frame::windows[ROOT_WIN_ID].contentH;
  const bool     IsRootScrollable  = rootContentH > Frame::size.h && Frame::size.h > 0 && Frame::size.w > 0;
  fat::Area      rootScrollbarArea = {1, Frame::size.h, Frame::size.w, 1};
  std::string    rootScrollbarStr;

  if (IsRootScrollable) {
    const int32_t  rootScrollY = Frame::windows[ROOT_WIN_ID].scrollY;
    const uint32_t thumbLen    = ScrollbarThumbLen(Frame::size.h, rootContentH);
    const uint32_t thumbStart  = ScrollbarThumbStart(Frame::size.h, rootContentH, rootScrollY);
    for (uint32_t r = 0; r < Frame::size.h; r++) {
      const bool IsInThumb = r >= thumbStart && r < thumbStart + thumbLen;
      rootScrollbarStr.append(VT_CUR_POS(Frame::size.w, 1 + r));
      rootScrollbarStr.append(IsInThumb ? ROOT_SCROLL_THUMB : ROOT_SCROLL_TRACK);
    }
  }

  const bool IsSameAreaAsRoot =
    oldRootScrollbarArea.x == rootScrollbarArea.x && oldRootScrollbarArea.y == rootScrollbarArea.y &&
    oldRootScrollbarArea.w == rootScrollbarArea.w && oldRootScrollbarArea.h == rootScrollbarArea.h;
  if (hasOldRootScrollbar &&
      (!IsRootScrollable || !IsSameAreaAsRoot || rootScrollbarStr != oldRootScrollbarStr)) {
    for (uint32_t r = 0; r < oldRootScrollbarArea.h; r++)
      renderBuffer += VT_CUR_POS(oldRootScrollbarArea.x, oldRootScrollbarArea.y + r) + VT_ERASE_RIGHT(1);
    dirty.push_back(oldRootScrollbarArea);
  }
  // Build bottom-to-top draw order: root/non-window widgets first, then
  // floating windows in z-order (border first, then child widgets), then
  // overlay widgets (e.g. open dropdowns) on top of everything else.
  std::vector<uint32_t> drawOrder;
  drawOrder.reserve(Frame::widgets.size());

  for (const auto &[id, n] : Frame::widgets) {
    const auto mit = widgetMeta.find(id);
    if (mit != widgetMeta.end() && mit->second.isOverlay)
      continue;
    if (mit == widgetMeta.end() || !mit->second.inWindow ||
        (!mit->second.isWindow && mit->second.windowId == ROOT_WIN_ID))
      drawOrder.push_back(id);
  }

  for (uint32_t winId : windowOrder) {
    for (const auto &[id, meta] : widgetMeta) {
      if (meta.inWindow && meta.isWindow && meta.windowId == winId) {
        drawOrder.push_back(id);
        break;
      }
    }
    for (const auto &[id, meta] : widgetMeta) {
      if (meta.inWindow && !meta.isWindow && !meta.isOverlay && meta.windowId == winId)
        drawOrder.push_back(id);
    }
  }

  for (const auto &[id, meta] : widgetMeta) {
    if (meta.isOverlay)
      drawOrder.push_back(id);
  }

  // If any window changed z-order relative to the previous frame, mark its
  // area dirty so it and any overlapping widgets repaint in the new order.
  for (size_t i = 0; i < windowOrder.size(); i++) {
    const uint32_t winID = windowOrder[i];
    const auto     oldIT = std::find(oldWindowOrder.begin(), oldWindowOrder.end(), winID);
    const bool     HasOrderChanged =
      oldIT == oldWindowOrder.end() || static_cast<size_t>(oldIT - oldWindowOrder.begin()) != i;
    if (!HasOrderChanged)
      continue;

    for (const auto &[id, meta] : widgetMeta) {
      if (meta.inWindow && meta.isWindow && meta.windowId == winID) {
        const auto WIT = Frame::widgets.find(id);
        if (WIT != Frame::widgets.end())
          dirty.push_back(WIT->second->a);
        break;
      }
    }
  }

  // Render new, modified, or exposed widgets in draw order so erased areas
  // reveal lower layers and later widgets remain painted on top.
  for (uint32_t id : drawOrder) {
    const auto &n       = Frame::widgets.at(id);
    const auto  o       = Frame::oldWidgets.find(id);
    const bool  HasChanged = (o == Frame::oldWidgets.end() || o->second->Different(n.get()));

    bool exposed = false;
    if (!HasChanged) {
      for (const auto &area : dirty) {
        if (overlaps(n->a, area)) {
          exposed = true;
          break;
        }
      }
    }

    if (HasChanged || exposed) {
      renderBuffer += VT_CUR_POS(n->a.x, n->a.y) + n->str;
      dirty.push_back(n->a);
    }
  }

  if (IsRootScrollable) {
    bool rootSbExposed = !hasOldRootScrollbar || !IsSameAreaAsRoot || rootScrollbarStr != oldRootScrollbarStr;
    if (!rootSbExposed) {
      for (const auto &area : dirty) {
        if (overlaps(rootScrollbarArea, area)) {
          rootSbExposed = true;
          break;
        }
      }
    }
    if (rootSbExposed) {
      renderBuffer += rootScrollbarStr;
      dirty.push_back(rootScrollbarArea);
    }
  }

  hasOldRootScrollbar  = IsRootScrollable;
  oldRootScrollbarArea = rootScrollbarArea;
  oldRootScrollbarStr  = std::move(rootScrollbarStr);
  ifat::SoftPrint(renderBuffer);

  ifat::Print(VT_SCR_FREEZE_D);

  // Clear previous frame state
  Frame::oldWidgets.clear();

  for (auto &[id, ptr] : Frame::widgets) {
    Frame::oldWidgets[id] = std::move(ptr);
  }

  oldWidgetMeta  = widgetMeta;
  oldWindowOrder = windowOrder;

  for (const auto &in : Frame::inputs) {
    if (in.action == MouseAction_RELEASE) {
      Frame::pressedWidgetActive = false;
      break;
    }
  }

  Frame::inputs.clear();
  Frame::keyInputs.clear();
  Frame::widgets.clear();
  widgetMeta.clear();

  // Pop the implicit root window (and any unclosed child windows) and commit
  // measured content dimensions for scroll clamping.
  PopAllWindows();
}

void fat::Start() {
  ifat::SoftPrint(VT_MOUSE_REPORT_E);
  ifat::SoftPrint(VT_SCR_ALT_E);
  ifat::SoftPrint(VT_CUR_INVIS_E);
  ifat::Print(VT_SCR_CLEAR);

  InputsThread = std::thread(&ifat::InputsThreadFunc);
  ifat::CookTerminal();

  std::signal(SIGINT, [](int) { fat::RequestStop(); });
}

void fat::Stop() {
  _StopSignaled.store(true);
  ifat::UncookTerminal();

  ifat::SoftPrint(VT_MOUSE_REPORT_D);
  ifat::SoftPrint(VT_CUR_INVIS_D);
  ifat::SoftPrint(VT_SCR_CLEAR);
  ifat::Print(VT_SCR_ALT_D);

  InputsThread.join();
}

namespace {
  struct ClipCell {
    uint8_t     width    = 1;
    bool        occupied = false;
    bool        wideCont = false;
    std::string glyph;
  };

  void ClipWidgetToArea(WidgetBase        &w,
                        const fat::Cursor &tempOrigin,
                        int32_t            realSX,
                        int32_t            realSY,
                        const fat::Area   &clip) {
    if (clip.w == 0 || clip.h == 0) {
      w.a = {0, 0, clip.x, clip.y};
      w.str.clear();
      return;
    }

    const int32_t clipLeft   = ClampToInt32(clip.x);
    const int32_t clipTop    = ClampToInt32(clip.y);
    const int32_t clipRight  = SaturatingAddInt32(clipLeft, ClampToInt32(clip.w));
    const int32_t clipBottom = SaturatingAddInt32(clipTop, ClampToInt32(clip.h));

    const int32_t visLeft   = std::max(realSX, clipLeft);
    const int32_t visTop    = std::max(realSY, clipTop);
    const int32_t visRight  = std::min(SaturatingAddInt32(realSX, ClampToInt32(w.a.w)), clipRight);
    const int32_t visBottom = std::min(SaturatingAddInt32(realSY, ClampToInt32(w.a.h)), clipBottom);

    if (visLeft >= visRight || visTop >= visBottom) {
      w.a = {0, 0, clip.x, clip.y};
      w.str.clear();
      return;
    }

    const size_t visH = static_cast<size_t>(visBottom - visTop);
    const size_t visW = static_cast<size_t>(visRight - visLeft);

    const int32_t         shiftX = SaturatingAddInt32(realSX, -ClampToInt32(tempOrigin.x));
    const int32_t         shiftY = SaturatingAddInt32(realSY, -ClampToInt32(tempOrigin.y));
    std::vector<ClipCell> grid(visW * visH);

    auto parseNum = [](const std::string &src, size_t &idx, int32_t fallback) -> int32_t {
      bool    hasDigit = false;
      int32_t val      = 0;
      while (idx < src.size() && src[idx] >= '0' && src[idx] <= '9') {
        const int32_t DIGIT = src[idx] - '0';
        val = val > (std::numeric_limits<int32_t>::max() - DIGIT) / 10 ? std::numeric_limits<int32_t>::max()
                                                                       : val * 10 + DIGIT;
        hasDigit = true;
        idx++;
      }
      return hasDigit ? val : fallback;
    };

    int32_t            vx  = ClampToInt32(tempOrigin.x);
    int32_t            vy  = ClampToInt32(tempOrigin.y);
    size_t             pos = 0;
    const std::string &src = w.str;

    // hell
    while (pos < src.size()) {
      if (src[pos] == '\033' && pos + 1 < src.size() && src[pos + 1] == '[') {
        size_t        idx   = pos + 2;
        const int32_t first = parseNum(src, idx, 0);
        if (idx < src.size() && src[idx] == ';') {
          idx++;
          const int32_t second = parseNum(src, idx, 1);
          if (idx < src.size() && src[idx] == 'H') {
            vy  = first > 0 ? first : 1;
            vx  = second > 0 ? second : 1;
            pos = idx + 1;
            continue;
          }
        } else if (idx < src.size() && src[idx] == 'C') {
          vx  = SaturatingAddInt32(vx, first > 0 ? first : 1);
          pos = idx + 1;
          continue;
        }
        // Skip unrecognized CSI sequence.
        while (idx < src.size() && !(src[idx] >= 0x40 && src[idx] <= 0x7e)) idx++;
        pos = (idx < src.size()) ? idx + 1 : src.size();
        continue;
      }

      const auto   step  = NextGrapheme(std::string_view(src).substr(pos));
      const size_t bytes = step[0];
      const size_t cells = step[1];
      if (bytes == 0)
        break;

      const std::string glyph = src.substr(pos, bytes);
      pos += bytes;

      if (cells == 0)
        continue;

      const int32_t startX = SaturatingAddInt32(vx, shiftX);
      const int32_t startY = SaturatingAddInt32(vy, shiftY);

      if (startY >= visTop && startY < visBottom) {
        const size_t r = static_cast<size_t>(startY - visTop);
        if (cells == 1) {
          if (startX >= visLeft && startX < visRight) {
            const size_t c       = static_cast<size_t>(startX - visLeft);
            grid[r * visW + c] = {1, true, false, glyph};
          }
        } else {
          const bool    IsLeading  = startX >= visLeft && startX < visRight;
          const int32_t trail   = SaturatingAddInt32(startX, 1);
          const bool    IsTraling = trail >= visLeft && trail < visRight;
          if (IsLeading && IsTraling) {
            const size_t c           = static_cast<size_t>(startX - visLeft);
            grid[r * visW + c]     = {2, true, false, glyph};
            grid[r * visW + c + 1] = {1, true, true, ""};
          } else if (IsLeading) {
            const size_t c       = static_cast<size_t>(startX - visLeft);
            grid[r * visW + c] = {1, true, false, " "};
          } else if (IsTraling) {
            const size_t c       = static_cast<size_t>(trail - visLeft);
            grid[r * visW + c] = {1, true, false, " "};
          }
        }
      }

      vx = SaturatingAddInt32(vx, ClampToInt32(static_cast<uint32_t>(cells)));
    }

    std::string out;
    for (size_t r = 0; r < visH; r++) {
      if (r > 0)
        out.append(VT_CUR_POS(
          static_cast<uint32_t>(visLeft),
          static_cast<uint32_t>(SaturatingAddInt32(visTop, ClampToInt32(static_cast<uint32_t>(r))))));

      size_t gap = 0;
      for (size_t c = 0; c < visW; c++) {
        const ClipCell &cell = grid[r * visW + c];
        if (!cell.occupied) {
          gap++;
          continue;
        }
        if (cell.wideCont)
          continue;

        if (gap > 0) {
          out.append(VT_CUR_MOVE_RIGHT(static_cast<uint32_t>(gap)));
          gap = 0;
        }
        out.append(cell.glyph);
      }
    }

    w.a.x = static_cast<uint32_t>(visLeft);
    w.a.y = static_cast<uint32_t>(visTop);
    w.a.w = static_cast<uint32_t>(visW);
    w.a.h = static_cast<uint32_t>(visH);
    w.str = std::move(out);
  }

  // When no window is open (e.g. legacy headless tests that skip Begin()),
  // Placement preserves the original drop-if-outside-frame behavior.
  struct Placement {
    bool        ok         = true;
    bool        chained    = false;
    bool        hasWindow  = false;
    bool        needsClip  = false;
    uint32_t    logicalH   = 0;
    uint32_t    logicalW   = 0;
    int32_t     screenX    = 0;
    int32_t     screenY    = 0;
    fat::Cursor tempOrigin = {0, 0};
    fat::Cursor contentPos = {0, 0};
    fat::Area   clipRect   = {0, 0, 0, 0};

    Placement(uint32_t width, uint32_t height) {
      fat::Cursor target = Frame::cur;

      if (Frame::slCalled) {
        chained = true;
        target  = Frame::slCur;
      } else if (Frame::slCalledLast) {
        target = Frame::slCurRev;
      }

      OpenWindow* win = CurrentWindow();
      if (win) {
        hasWindow  = true;
        contentPos = target;

        logicalW = width;
        logicalH = height;

        if (Frame::slCalled) {
          if (!Frame::slCalledLast)
            Frame::slCurRev = Frame::cur;

          Frame::slCalled = false;
        } else if (Frame::slCalledLast) {
          Frame::slCalledLast = false;
        }

        const fat::Area &vp = tableStack.empty() ? win->viewport : Frame::clip;

        // Record logical content bounds relative to viewport origin.
        // Inside a table cell, EndTable() records the table's exact outer bounds instead.
        if (tableStack.empty()) {
          const uint32_t relativeX = uint32_t(target.x) >= vp.x ? uint32_t(target.x) - vp.x : 0;
          const uint32_t relativeY = uint32_t(target.y) >= vp.y ? uint32_t(target.y) - vp.y : 0;
          const uint32_t endX = SaturatingAdd32(relativeX, width);
          const uint32_t endY = SaturatingAdd32(relativeY, height);
          if (endX > win->contentMaxX)
            win->contentMaxX = static_cast<uint32_t>(endX);
          if (endY > win->contentMaxY)
            win->contentMaxY = static_cast<uint32_t>(endY);
        }

        // Map content position into screen space using signed 32-bit math.
        screenX = SignedDifference32(target.x, static_cast<uint32_t>(win->scrollX));
        screenY = SignedDifference32(target.y, static_cast<uint32_t>(win->scrollY));

        const int32_t vpX      = ClampToInt32(vp.x);
        const int32_t vpY      = ClampToInt32(vp.y);
        const int32_t vpRight  = SaturatingAddInt32(vpX, ClampToInt32(vp.w));
        const int32_t vpBottom = SaturatingAddInt32(vpY, ClampToInt32(vp.h));
        const bool    OriginatedWithin =
          vp.w > 0 && vp.h > 0 && screenX >= vpX && screenY >= vpY && screenX < vpRight && screenY < vpBottom;
        const bool DoesIntersect =
          vp.w > 0 && vp.h > 0 &&
          ((width == 0 || height == 0)
             ? OriginatedWithin
             : (SaturatingAddInt32(screenX, ClampToInt32(width)) > vpX && screenX < vpRight &&
                SaturatingAddInt32(screenY, ClampToInt32(height)) > vpY && screenY < vpBottom));

        if (!DoesIntersect) {
          // Completely outside the viewport: advance content cursor and SameLine
          // bookkeeping without creating a drawable or clickable widget.
          ok = false;
          AdvanceContent(win, {logicalW, logicalH, contentPos.x, contentPos.y});
          return;
        }

        const bool IsFullyInside = OriginatedWithin &&
                                 (width == 0 || width <= static_cast<uint32_t>(vpRight - screenX)) &&
                                 (height == 0 || height <= static_cast<uint32_t>(vpBottom - screenY));

        if (IsFullyInside) {
          tempOrigin = {static_cast<uint32_t>(screenX), static_cast<uint32_t>(screenY)};
          needsClip  = false;
        } else {
          tempOrigin = (screenX < 1 || screenY < 1)
                         ? fat::Cursor {1, 1}
                         : fat::Cursor {static_cast<uint32_t>(screenX), static_cast<uint32_t>(screenY)};
          clipRect   = vp;
          needsClip  = true;
        }

        Frame::cur = tempOrigin;
        ok         = true;
        return;
      }

      // No open window (headless test mode): drop anything outside fallbackClip.
      const fat::Area  fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
      const fat::Area &clip         = (Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip;

      if (target.x < clip.x || target.y < clip.y || target.x - clip.x >= clip.w ||
          target.y - clip.y >= clip.h)
        ok = false;
      else if ((width != 0 && width > clip.w - (target.x - clip.x)) ||
               (height != 0 && height > clip.h - (target.y - clip.y)))
        ok = false;

      if (!ok) {
        Frame::slCalled     = false;
        Frame::slCalledLast = false;
        return;
      }

      if (Frame::slCalled) {
        if (!Frame::slCalledLast)
          Frame::slCurRev = Frame::cur;

        Frame::slCalled = false;
      } else if (Frame::slCalledLast)
        Frame::slCalledLast = false;

      Frame::cur = target;
    }

    void Clip(WidgetBase &w) const {
      if (needsClip)
        ClipWidgetToArea(w, tempOrigin, screenX, screenY, clipRect);
    }

    void AdvanceContent(OpenWindow* win, const fat::Area &contentArea) {
      if (win)
        win->hasWidget = true;

      Frame::slCur        = {SaturatingAdd32(contentArea.x, contentArea.w), contentArea.y};
      Frame::slCalledLast = chained;

      if (!chained) {
        Frame::cur = {contentArea.x, SaturatingAdd32(contentArea.y, contentArea.h)};
        return;
      }

      const uint32_t bottom = SaturatingAdd32(contentArea.y, contentArea.h);
      if (bottom > Frame::slCurRev.y)
        Frame::slCurRev.y = bottom;

      Frame::cur = Frame::slCurRev;
    }

    void Finish(const fat::Area &a) {
      if (hasWindow) {
        AdvanceContent(CurrentWindow(), {logicalW, logicalH, contentPos.x, contentPos.y});
        return;
      }

      Frame::slCur        = {SaturatingAdd32(a.x, a.w), a.y};
      Frame::slCalledLast = chained;

      if (!chained)
        return;

      // Widgets that come after the chain start below its lowest edge.
      const uint32_t bottom = SaturatingAdd32(a.y, a.h);
      if (bottom > Frame::slCurRev.y)
        Frame::slCurRev.y = bottom;

      Frame::cur = Frame::slCurRev;
    }
  };
}  // namespace

void fat::SameLine() {
  if (OpenWindow* win = CurrentWindow()) {
    if (!win->hasWidget)
      return;
  } else if (Frame::widgets.empty())
    return;

  Frame::slCalled = true;
}

namespace {
  void ApplyWidgetProps(WidgetBase &w, const fat::Properties &props) {
    w.props = props;

    if (!props.visible) {
      w.str.clear();
      return;
    }

    std::string sgr     = "";
    auto        addCode = [&](const std::string &code) {
      if (!sgr.empty())
        sgr += ';';
      sgr.append(code);
    };

    if (props.bold)
      addCode("1");
    if (props.dim)
      addCode("2");
    if (props.italic)
      addCode("3");
    if (props.underline)
      addCode("4");
    if (props.fgColor.IsSet())
      addCode("38;2;" + std::to_string(props.fgColor.r) + ';' + std::to_string(props.fgColor.g) + ';' +
              std::to_string(props.fgColor.b));
    if (props.bgColor.IsSet())
      addCode("48;2;" + std::to_string(props.bgColor.r) + ';' + std::to_string(props.bgColor.g) + ';' +
              std::to_string(props.bgColor.b));

    if (!sgr.empty() && !w.str.empty())
      w.str = "\033[" + sgr + "m" + w.str + "\033[0m";
  }
}  // namespace

bool fat::Text(std::string s, const Properties &props) {
  const uint32_t cells = static_cast<uint32_t>(StringSizes(s)[1]);
  Placement      p(cells, 1);

  if (!p.ok)
    return false;

  auto w = std::make_unique<TextWidget>(std::move(s));
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool WasClicked = w->Clicked();

  p.Finish(w->a);

  AddToFrame(std::move(w));

  return WasClicked;
}

bool fat::Rect(fat::Size size, const Properties &props) {
  Placement p(SaturatingAdd32(size.w, 2), SaturatingAdd32(size.h, 2));

  if (!p.ok)
    return false;

  auto w = std::make_unique<RectWidget>(size);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool WasClicked = w->Clicked();

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return WasClicked;
}

bool fat::Slider(uint32_t          id,
                 int32_t*          value,
                 int32_t           min,
                 int32_t           max,
                 uint32_t          width,
                 const Properties &props) {
  if (width == 0)
    return false;

  Placement p(width, 1);

  if (!p.ok)
    return false;

  auto w = std::make_unique<SliderWidget>(id, value, min, max, width, props);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool HasChanged = w->changed;

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return HasChanged;
}

bool fat::Checkbox(std::string label, bool* checked, const Properties &props) {
  const uint32_t labelCells = static_cast<uint32_t>(StringSizes(label)[1]);
  const uint32_t width      = SaturatingAdd32(3, label.empty() ? 0 : SaturatingAdd32(1, labelCells));

  Placement p(width, 1);

  if (!p.ok)
    return false;

  auto w = std::make_unique<CheckboxWidget>(std::move(label), checked, props);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool IsToggled = w->toggled;

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return IsToggled;
}

bool fat::TextInput(uint32_t id, std::string* text, uint32_t width, const Properties &props) {
  if (width == 0)
    return false;

  Placement p(width, 1);

  if (!p.ok)
    return false;

  auto w = std::make_unique<TextInputWidget>(id, text, width, props);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool HasChanged = w->changed;

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return HasChanged;
}

bool fat::Dropdown(uint32_t                        id,
                   const std::vector<std::string> &options,
                   int32_t*                        selectedIndex,
                   uint32_t                        width,
                   const Properties               &props) {
  const uint32_t finalW = DropdownWidth(options, width);
  Placement      p(finalW, 1);

  if (!p.ok)
    return false;

  auto w = std::make_unique<DropdownWidget>(id, options, selectedIndex, finalW, props);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool HasChanged = w->changed;

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return HasChanged;
}

bool fat::Button(std::string s, const Properties &props) {
  const uint32_t cells = static_cast<uint32_t>(StringSizes(s)[1]);

  Placement p(SaturatingAdd32(cells, 4), 3);

  if (!p.ok)
    return false;

  auto w = std::make_unique<ButtonWidget>(s);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool WasClicked = w->Clicked();

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return WasClicked;
}

bool fat::Table(const std::vector<std::string>              &headers,
                const std::vector<std::vector<std::string>> &rows,
                const Properties                            &props) {
  const std::vector<uint32_t> colWidths = TableColumnWidths(headers, rows);
  const uint32_t              width     = TableTotalWidth(colWidths);
  const uint32_t              height    = TableTotalHeight(!headers.empty(), rows.size());

  if (width == 0 || height == 0)
    return false;

  Placement p(width, height);

  if (!p.ok)
    return false;

  auto w = std::make_unique<TableWidget>(headers, rows);
  p.Clip(*w);
  ApplyWidgetProps(*w, props);

  const bool WasClicked = w->Clicked();

  p.Finish(w->a);

  AddToFrame(std::move(w));
  return WasClicked;
}

void fat::SetCursor(Position c) {
  Frame::cur.x = c.x;
  Frame::cur.y = c.y;

  Frame::slCalled     = false;
  Frame::slCalledLast = false;
}

fat::Position fat::GetCursor() {
  return {Frame::cur.x, Frame::cur.y};
}

bool ifat::StopSignaled() {
  return _StopSignaled.load();
}

bool fat::StopRequested() {
  return _StopSignaled.load();
}

void fat::RequestStop() {
  _StopSignaled.store(true);
}

uint32_t fat::ElapsedSinceBegin(bool micro) {
  return micro ? CHRONOELAPSEDMICRO(Frame::beginPoint) : CHRONOELAPSEDMS(Frame::beginPoint);
}

fat::Size fat::GetFrameSize() {
  return {Frame::size.w, Frame::size.h};
}

fat::WindowInfo fat::GetWindowInfo(uint32_t id) {
  const auto it = Frame::windows.find(id);
  if (it == Frame::windows.end())
    return {};

  const WindowState &state    = it->second;
  const OpenWindow*  win      = CurrentWindow();
  const bool         IsActive = win && win->id == id;

  WindowInfo info;
  info.pos      = IsActive ? fat::Position {win->viewport.x, win->viewport.y} : state.pos;
  info.size     = IsActive ? fat::Size {win->viewport.w, win->viewport.h} : state.size;
  info.scrollX  = IsActive ? win->scrollX : state.scrollX;
  info.scrollY  = IsActive ? win->scrollY : state.scrollY;
  info.contentW = IsActive ? win->contentMaxX : state.contentW;
  info.contentH = IsActive ? win->contentMaxY : state.contentH;
  return info;
}

fat::WindowInfo fat::GetWindowInfo() {
  const OpenWindow* win = CurrentWindow();
  return win ? GetWindowInfo(win->id) : GetWindowInfo(ROOT_WIN_ID);
}

void fat::SetWindowScroll(int32_t scrollX, int32_t scrollY) {
  OpenWindow* win = CurrentWindow();
  if (!win)
    return;

  const int32_t clampX = scrollX < 0 ? 0 : scrollX;
  const int32_t clampY = scrollY < 0 ? 0 : scrollY;
  win->scrollX         = clampX;
  win->scrollY         = clampY;

  WindowState &state = Frame::windows[win->id];
  state.scrollX      = clampX;
  state.scrollY      = clampY;
}

namespace {
  bool Inside(uint32_t x, uint32_t y, const fat::Area &a) {
    return x >= a.x && x - a.x < a.w && y >= a.y && y - a.y < a.h;
  }

  int32_t ScrollFromRow(uint32_t row, uint32_t trackStart, uint32_t trackLen, uint32_t contentH) {
    if (contentH <= trackLen || trackLen == 0)
      return 0;
    const int32_t maxScroll = ClampToInt32(contentH - trackLen);

    const uint32_t thumbLen    = ScrollbarThumbLen(trackLen, contentH);
    const uint32_t maxThumbPos = trackLen - thumbLen;
    if (maxThumbPos == 0)
      return row <= trackStart ? 0 : maxScroll;

    const int32_t maxThumbPos_s = ClampToInt32(maxThumbPos);
    int32_t       desiredThumbStart =
      SaturatingAddInt32(SignedDifference32(row, trackStart), -ClampToInt32(thumbLen / 2));
    if (desiredThumbStart < 0)
      desiredThumbStart = 0;
    if (desiredThumbStart > maxThumbPos_s)
      desiredThumbStart = maxThumbPos_s;

    return static_cast<int32_t>(MulDivRound(static_cast<uint32_t>(desiredThumbStart),
                                            static_cast<uint32_t>(maxScroll),
                                            static_cast<uint32_t>(maxThumbPos_s)));
  }
}  // namespace

bool fat::BeginWindow(uint32_t id, std::string title, Size size, const Properties &props) {
  auto &state = Frame::windows[id];

  // First frame this window appears: place it at the current cursor and keep its initial size.
  if (!state.placed) {
    state.pos    = {Frame::cur.x, Frame::cur.y};
    state.placed = true;
  }
  if (!state.hasSize || size != state.requestedSize) {
    state.size          = size;
    state.requestedSize = size;
    state.hasSize       = true;
  }

  // The window border adds 2 to each dimension, so check if it fits.
  uint32_t winW = SaturatingAdd32(state.size.w, 2);
  uint32_t winH = SaturatingAdd32(state.size.h, 2);

  if (state.pos.x > Frame::size.w || state.pos.y > Frame::size.h || winW - 1 > Frame::size.w - state.pos.x ||
      winH - 1 > Frame::size.h - state.pos.y)
    return false;

  RegisterWindowOrder(id);

  // Hit-test the top border (middle third moves when resizable; whole top border moves when NoResize),
  // other border cells (resize when resizable), and scrollbar.
  const bool HasScrollbar  = state.contentH > state.size.h && state.size.h > 0;

  if (props.visible && props.enabled)
    for (const auto &in : Frame::inputs) {
      if (in.col > Frame::size.w || in.row > Frame::size.h)
        continue;

      const uint32_t LEFT    = state.pos.x;
      const uint32_t TOP     = state.pos.y;
      const uint32_t CURWINW = SaturatingAdd32(state.size.w, 2);
      const uint32_t CURWINH = SaturatingAdd32(state.size.h, 2);
      const uint32_t RIGHT   = SaturatingAdd32(LEFT, CURWINW - 1);
      const uint32_t BOTTOM  = SaturatingAdd32(TOP, CURWINH - 1);

      const bool OnTop    = in.row == TOP && in.col >= LEFT && in.col <= RIGHT;
      const bool OnBottom = in.row == BOTTOM && in.col >= LEFT && in.col <= RIGHT;
      const bool OnLeft   = in.col == LEFT && in.row >= TOP && in.row <= BOTTOM;
      const bool OnRight  = in.col == RIGHT && in.row >= TOP && in.row <= BOTTOM;

      const uint32_t thirdStart      = SaturatingAdd32(LEFT, CURWINW / 3);
      const uint32_t thirdEnd        = RIGHT - CURWINW / 3;
      const bool     OverTopMiddle = OnTop && in.col >= thirdStart && in.col <= thirdEnd;
      const bool     OverMove        = props.noResize ? OnTop : OverTopMiddle;

      fat::Area  curScrollbar  = {1, state.size.h, RIGHT, SaturatingAdd32(TOP, 1)};
      const bool OverScrollbar = HasScrollbar && Inside(in.col, in.row, curScrollbar);
      const bool OverResize =
        !props.noResize && !OverMove && !OverScrollbar && (OnTop || OnBottom || OnLeft || OnRight);

      uint32_t   topWinId = 0;
      const bool TOPMOST  = !TopMostWindowAt(in.col, in.row, topWinId) || topWinId == id;

      if (in.action == MouseAction_LEFTPRESS && OverMove && TOPMOST) {
        state.dragging        = true;
        Frame::activeWindowID = id;
        state.grabDX          = SignedDifference32(in.col, state.pos.x);
        state.grabDY          = SignedDifference32(in.row, state.pos.y);
      } else if (in.action == MouseAction_LEFTDRAG && state.dragging && Frame::activeWindowID == id) {
        int32_t nextX = SaturatingSubtractInt32(in.col, state.grabDX);
        int32_t nextY = SaturatingSubtractInt32(in.row, state.grabDY);

        const int32_t maxX = SaturatingAddInt32(SignedDifference32(Frame::size.w, CURWINW), 1);
        const int32_t maxY = SaturatingAddInt32(SignedDifference32(Frame::size.h, CURWINH), 1);

        if (nextX < 1)
          nextX = 1;
        else if (nextX > maxX)
          nextX = maxX;

        if (nextY < 1)
          nextY = 1;
        else if (nextY > maxY)
          nextY = maxY;

        state.pos.x = static_cast<uint32_t>(nextX);
        state.pos.y = static_cast<uint32_t>(nextY);
      } else if (in.action == MouseAction_LEFTPRESS && OverResize && TOPMOST) {
        state.resizing        = true;
        state.resizeLeft      = OnLeft;
        state.resizeRight     = OnRight;
        state.resizeTop       = OnTop;
        state.resizeBottom    = OnBottom;
        state.resizeStartCol  = in.col;
        state.resizeStartRow  = in.row;
        state.resizeStartPos  = state.pos;
        state.resizeStartSize = state.size;
        Frame::activeWindowID = id;
      } else if (in.action == MouseAction_LEFTDRAG && state.resizing && Frame::activeWindowID == id) {
        const int32_t dragX = int32_t(in.col) - int32_t(state.resizeStartCol);
        const int32_t dragY = int32_t(in.row) - int32_t(state.resizeStartRow);

        int32_t newX = ClampToInt32(state.resizeStartPos.x);
        int32_t newY = ClampToInt32(state.resizeStartPos.y);
        int32_t newW = ClampToInt32(state.resizeStartSize.w);
        int32_t newH = ClampToInt32(state.resizeStartSize.h);

        if (state.resizeRight) {
          newW = SaturatingAddInt32(newW, dragX);
          const int32_t maxW =
            SaturatingSubtractInt32(SaturatingSubtractInt32(ClampToInt32(Frame::size.w), newX), 1);
          if (newW < 1)
            newW = 1;
          else if (newW > maxW)
            newW = maxW;
        }

        if (state.resizeLeft) {
          const int32_t fixedRight = ClampToInt32(
            SaturatingAdd32(state.resizeStartPos.x, SaturatingAdd32(state.resizeStartSize.w, 1)));
          newX               = SaturatingAddInt32(newX, dragX);
          const int32_t maxX = SaturatingSubtractInt32(fixedRight, 2);
          if (newX < 1)
            newX = 1;
          else if (newX > maxX)
            newX = maxX;
          newW = SaturatingSubtractInt32(SaturatingSubtractInt32(fixedRight, newX), 1);
        }

        if (state.resizeBottom) {
          newH = SaturatingAddInt32(newH, dragY);
          const int32_t maxH =
            SaturatingSubtractInt32(SaturatingSubtractInt32(ClampToInt32(Frame::size.h), newY), 1);
          if (newH < 1)
            newH = 1;
          else if (newH > maxH)
            newH = maxH;
        }

        if (state.resizeTop) {
          const int32_t fixedBottom = ClampToInt32(
            SaturatingAdd32(state.resizeStartPos.y, SaturatingAdd32(state.resizeStartSize.h, 1)));
          newY               = SaturatingAddInt32(newY, dragY);
          const int32_t maxY = SaturatingSubtractInt32(fixedBottom, 2);
          if (newY < 1)
            newY = 1;
          else if (newY > maxY)
            newY = maxY;
          newH = SaturatingSubtractInt32(SaturatingSubtractInt32(fixedBottom, newY), 1);
        }

        state.pos.x  = static_cast<uint32_t>(newX);
        state.pos.y  = static_cast<uint32_t>(newY);
        state.size.w = static_cast<uint32_t>(newW);
        state.size.h = static_cast<uint32_t>(newH);
      } else if (in.action == MouseAction_LEFTPRESS && OverScrollbar && TOPMOST) {
        state.scrolling       = true;
        Frame::activeWindowID = id;
        state.scrollY         = ScrollFromRow(in.row, curScrollbar.y, state.size.h, state.contentH);
      } else if (in.action == MouseAction_LEFTDRAG && state.scrolling && Frame::activeWindowID == id) {
        state.scrollY = ScrollFromRow(in.row, curScrollbar.y, state.size.h, state.contentH);
      } else if (in.action == MouseAction_RELEASE && state.dragging && Frame::activeWindowID == id) {
        state.dragging        = false;
        Frame::activeWindowID = 0;
      } else if (in.action == MouseAction_RELEASE && state.resizing && Frame::activeWindowID == id) {
        state.resizing        = false;
        state.resizeLeft      = false;
        state.resizeRight     = false;
        state.resizeTop       = false;
        state.resizeBottom    = false;
        Frame::activeWindowID = 0;
      } else if (in.action == MouseAction_RELEASE && state.scrolling && Frame::activeWindowID == id) {
        state.scrolling       = false;
        Frame::activeWindowID = 0;
      }
    }

  // Draw the window widget (border + title).
  ClampScroll(state, {state.size.w, state.size.h, state.pos.x + 1, state.pos.y + 1});
  auto w = std::make_unique<WindowWidget>(id, title, state.size, state.pos, state.contentH, state.scrollY);
  ApplyWidgetProps(*w, props);

  const uint32_t winIID = w->iid;
  AddToFrame(std::move(w));
  widgetMeta[winIID] = {
    true,
    true,
    false,
    id,
    {Frame::size.w, Frame::size.h, 1, 1}
  };

  PushWindow(id, {state.size.w, state.size.h, state.pos.x + 1, state.pos.y + 1});

  return true;
}

void fat::EndWindow() {
  if (windowStack.empty() || windowStack.back().isRoot)
    return;

  PopWindow();
}

bool fat::BeginTable(uint32_t id, uint32_t cols, uint32_t rows, const Properties &props) {
  if (cols == 0 || rows == 0)
    return false;

  TableState &state = Frame::tables[id];
  if (state.colWidths.size() != cols) {
    state.colWidths.resize(cols, DEFAULT_COL_W);
    state.colUserResized.resize(cols, false);
    state.colNoResize.resize(cols, false);
    state.resizingCol = false;
  }
  if (state.rowHeights.size() != rows) {
    state.rowHeights.resize(rows, DEFAULT_ROW_H);
    state.rowUserResized.resize(rows, false);
    state.resizingRow = false;
  }
  state.cols = cols;
  state.rows = rows;

  // Handle axis-only divider resizing using the previous frame's layout.
  if (state.hasLayout && props.visible && props.enabled) {
    const int32_t left   = state.lastScreenX;
    const int32_t top    = state.lastScreenY;
    const int32_t right  = SaturatingAddInt32(left, ClampToInt32(state.totalW)) - 1;
    const int32_t bottom = SaturatingAddInt32(top, ClampToInt32(state.totalH)) - 1;

    int32_t              curX = SaturatingAddInt32(left, 1);
    std::vector<int32_t> verDivX(cols);
    for (uint32_t c = 0; c < cols; c++) {
      curX          = SaturatingAddInt32(curX, ClampToInt32(state.colWidths.at(c)));
      verDivX.at(c) = curX;
      curX          = SaturatingAddInt32(curX, 1);
    }

    int32_t              curY = SaturatingAddInt32(top, 1);
    std::vector<int32_t> horDivY(rows);
    for (uint32_t r = 0; r < rows; r++) {
      curY          = SaturatingAddInt32(curY, ClampToInt32(state.rowHeights.at(r)));
      horDivY.at(r) = curY;
      curY          = SaturatingAddInt32(curY, 1);
    }

    for (const auto &in : Frame::inputs) {
      if (in.col > Frame::size.w || in.row > Frame::size.h)
        continue;

      const int32_t mx = int32_t(in.col);
      const int32_t my = int32_t(in.row);

      if (in.action == MouseAction_LEFTPRESS) {
        uint32_t overlayIid = 0;
        if (TopMostOverlayAt(in.col, in.row, overlayIid))
          continue;

        uint32_t          topWinId = 0;
        const OpenWindow* win      = CurrentWindow();
        if (win && !win->isRoot && TopMostWindowAt(in.col, in.row, topWinId) && topWinId != win->id)
          continue;

        uint32_t hitCol = std::numeric_limits<uint32_t>::max();
        if (my >= top && my <= bottom) {
          for (uint32_t c = 0; c < cols; c++)
            if (mx == verDivX[c]) {
              hitCol = c;
              break;
            }
        }

        uint32_t hitRow = std::numeric_limits<uint32_t>::max();
        if (mx >= left && mx <= right) {
          for (uint32_t r = 0; r < rows; r++)
            if (my == horDivY[r]) {
              hitRow = r;
              break;
            }
        }

        // Ignore corner intersections and border edges that match both axes.
        const bool onVert  = hitCol != std::numeric_limits<uint32_t>::max();
        const bool onHoriz = hitRow != std::numeric_limits<uint32_t>::max();
        const bool onTop   = (my == top && mx >= left && mx <= right);
        const bool onLeft  = (mx == left && my >= top && my <= bottom);

        if (onVert && !onHoriz && !onTop && !props.noResize && !state.colNoResize[hitCol]) {
          state.resizingCol      = true;
          state.resizingRow      = false;
          state.resizeIndex      = static_cast<uint32_t>(hitCol);
          state.resizeStartMouse = mx;
          state.resizeStartSize  = state.colWidths.at(hitCol);
        } else if (onHoriz && !onVert && !onLeft && !props.noResize && !state.rowsNoResize) {
          state.resizingRow      = true;
          state.resizingCol      = false;
          state.resizeIndex      = static_cast<uint32_t>(hitRow);
          state.resizeStartMouse = my;
          state.resizeStartSize  = state.rowHeights.at(hitRow);
        }
      } else if (in.action == MouseAction_LEFTDRAG) {
        if (state.resizingCol && state.resizeIndex < cols) {
          const int32_t nextW = std::max<int32_t>(
            1,
            SaturatingAddInt32(ClampToInt32(state.resizeStartSize), mx - state.resizeStartMouse));
          state.colWidths.at(state.resizeIndex)      = static_cast<uint32_t>(nextW);
          state.colUserResized.at(state.resizeIndex) = true;
        } else if (state.resizingRow && state.resizeIndex < rows) {
          const int32_t nextH = std::max<int32_t>(
            1,
            SaturatingAddInt32(ClampToInt32(state.resizeStartSize), my - state.resizeStartMouse));
          state.rowHeights.at(state.resizeIndex)     = static_cast<uint32_t>(nextH);
          state.rowUserResized.at(state.resizeIndex) = true;
        }
      } else if (in.action == MouseAction_RELEASE) {
        state.resizingCol = false;
        state.resizingRow = false;
      }
    }
  }

  OpenTable tbl;
  tbl.id                = id;
  tbl.cols              = cols;
  tbl.rows              = rows;
  tbl.gridIID           = currentWidgetIID++;
  tbl.props             = props;
  tbl.savedClip         = Frame::clip;
  tbl.savedCur          = Frame::cur;
  tbl.savedSlCalled     = Frame::slCalled;
  tbl.savedSlCalledLast = Frame::slCalledLast;
  tbl.savedSlCur        = Frame::slCur;
  tbl.savedSlCurRev     = Frame::slCurRev;
  tbl.savedChained      = Frame::slCalled;

  if (Frame::slCalled) {
    tbl.origin = Frame::slCur;
    if (!Frame::slCalledLast)
      tbl.savedSlCurRev = Frame::cur;
  } else if (Frame::slCalledLast) {
    tbl.origin = Frame::slCurRev;
  } else {
    tbl.origin = Frame::cur;
  }

  Frame::slCalled     = false;
  Frame::slCalledLast = false;

  tableStack.push_back(tbl);
  return true;
}

bool fat::TableNextRow(const Properties &props) {
  if (tableStack.empty())
    return false;

  OpenTable &tbl = tableStack.back();
  tbl.curRow++;
  tbl.curCol = std::numeric_limits<uint32_t>::max();

  if (tbl.curRow >= tbl.rows)
    return false;

  TableState &state = Frame::tables.at(tbl.id);
  if (tbl.curRow == 0) {
    const uint32_t h   = props.h > 0 ? props.h : DEFAULT_ROW_H;
    state.rowsNoResize = tbl.props.noResize || props.noResize;
    for (uint32_t r = 0; r < tbl.rows; r++)
      if (!state.rowUserResized.at(r))
        state.rowHeights.at(r) = h;
  }

  Frame::clip         = tbl.savedClip;
  Frame::slCalled     = false;
  Frame::slCalledLast = false;
  return true;
}

bool fat::TableNextRow(int32_t height) {
  if (tableStack.empty())
    return false;

  OpenTable &tbl = tableStack.back();
  tbl.curRow++;
  tbl.curCol = std::numeric_limits<uint32_t>::max();

  if (tbl.curRow >= tbl.rows)
    return false;

  TableState    &state = Frame::tables[tbl.id];
  const uint32_t r     = tbl.curRow;
  const uint32_t h     = height > 0 ? static_cast<uint32_t>(height) : DEFAULT_ROW_H;

  if (!state.rowUserResized.at(r))
    state.rowHeights.at(r) = h;

  Frame::clip         = tbl.savedClip;
  Frame::slCalled     = false;
  Frame::slCalledLast = false;
  return true;
}

bool fat::TableNextColumn(const Properties &props) {
  if (tableStack.empty())
    return false;

  OpenTable &tbl = tableStack.back();
  if (tbl.curRow >= tbl.rows)
    return false;

  tbl.curCol++;
  if (tbl.curCol >= tbl.cols)
    return false;

  TableState    &state = Frame::tables.at(tbl.id);
  const uint32_t col   = tbl.curCol;
  const uint32_t row   = tbl.curRow;

  // Only columns within row 0 configure column width and column resize lock.
  if (row == 0) {
    const uint32_t w          = props.w > 0 ? props.w : DEFAULT_COL_W;
    state.colNoResize.at(col) = tbl.props.noResize || props.noResize;
    if (!state.colUserResized.at(col))
      state.colWidths.at(col) = w;
  }

  uint32_t cellX = SaturatingAdd32(tbl.origin.x, 1);
  for (uint32_t i = 0; i < col; i++)
    cellX = SaturatingAdd32(cellX, SaturatingAdd32(state.colWidths.at(i), 1));

  uint32_t cellY = SaturatingAdd32(tbl.origin.y, 1);
  for (uint32_t i = 0; i < row; i++)
    cellY = SaturatingAdd32(cellY, SaturatingAdd32(state.rowHeights.at(i), 1));

  const uint32_t cellW = state.colWidths.at(col);
  const uint32_t cellH = state.rowHeights.at(row);

  const OpenWindow* win     = CurrentWindow();
  const int32_t     scrollX = win ? win->scrollX : 0;
  const int32_t     scrollY = win ? win->scrollY : 0;
  const int32_t     scrX    = SignedDifference32(cellX, static_cast<uint32_t>(scrollX));
  const int32_t     scrY    = SignedDifference32(cellY, static_cast<uint32_t>(scrollY));

  const fat::Area cellScreen = {cellW,
                                cellH,
                                static_cast<uint32_t>(std::max<int32_t>(0, scrX)),
                                static_cast<uint32_t>(std::max<int32_t>(0, scrY))};

  fat::Area effectiveCell = cellScreen;
  if (scrX < 0) {
    const uint32_t cut = static_cast<uint32_t>(-(scrX + 1)) + 1;
    effectiveCell.w    = effectiveCell.w > cut ? effectiveCell.w - cut : 0;
    effectiveCell.x    = 0;
  }
  if (scrY < 0) {
    const uint32_t cut = static_cast<uint32_t>(-(scrY + 1)) + 1;
    effectiveCell.h    = effectiveCell.h > cut ? effectiveCell.h - cut : 0;
    effectiveCell.y    = 0;
  }

  Frame::clip         = IntersectArea(tbl.savedClip, effectiveCell);
  Frame::cur          = {cellX, cellY};
  Frame::slCalled     = false;
  Frame::slCalledLast = false;
  return true;
}

void fat::EndTable() {
  if (tableStack.empty())
    return;

  const OpenTable table = tableStack.back();
  tableStack.pop_back();

  TableState    &state  = Frame::tables[table.id];
  const uint32_t totalW = TableGridWidth(state.colWidths);
  const uint32_t totalH = TableGridHeight(state.rowHeights);

  OpenWindow*   win     = CurrentWindow();
  const int32_t scrollX = win ? win->scrollX : 0;
  const int32_t scrollY = win ? win->scrollY : 0;
  const int32_t scrX    = SignedDifference32(table.origin.x, static_cast<uint32_t>(scrollX));
  const int32_t scrY    = SignedDifference32(table.origin.y, static_cast<uint32_t>(scrollY));

  state.origin      = table.origin;
  state.lastScreenX = scrX;
  state.lastScreenY = scrY;
  state.totalW      = totalW;
  state.totalH      = totalH;
  state.hasLayout   = true;

  // Restore enclosing clip/cursor state before emitting the table grid.
  Frame::clip         = table.savedClip;
  Frame::cur          = table.savedCur;
  Frame::slCalled     = table.savedSlCalled;
  Frame::slCalledLast = table.savedSlCalledLast;
  Frame::slCur        = table.savedSlCur;
  Frame::slCurRev     = table.savedSlCurRev;

  if (win && tableStack.empty()) {
    const fat::Area &vp   = win->viewport;
    const uint32_t   RELX = uint32_t(table.origin.x) >= vp.x ? uint32_t(table.origin.x) - vp.x : 0;
    const uint32_t   RELY = uint32_t(table.origin.y) >= vp.y ? uint32_t(table.origin.y) - vp.y : 0;
    const uint32_t   ENDX = SaturatingAdd32(RELX, totalW);
    const uint32_t   ENDY = SaturatingAdd32(RELY, totalH);
    if (ENDX > win->contentMaxX)
      win->contentMaxX = static_cast<uint32_t>(ENDX);
    if (ENDY > win->contentMaxY)
      win->contentMaxY = static_cast<uint32_t>(ENDY);
    win->hasWidget = true;
  }

  // Emit grid widget behind its cell widgets using the IID reserved in BeginTable().
  const fat::Area &clip       = table.savedClip;
  const int32_t    clipX      = ClampToInt32(clip.x);
  const int32_t    clipY      = ClampToInt32(clip.y);
  const int32_t    clipRight  = SaturatingAddInt32(clipX, ClampToInt32(clip.w));
  const int32_t    clipBottom = SaturatingAddInt32(clipY, ClampToInt32(clip.h));
  const int32_t    tableEndX  = SaturatingAddInt32(scrX, ClampToInt32(totalW));
  const int32_t    tableEndY  = SaturatingAddInt32(scrY, ClampToInt32(totalH));
  const bool       Intersects = clip.w > 0 && clip.h > 0 && tableEndX > clipX && scrX < clipRight &&
                                tableEndY > clipY && scrY < clipBottom;

  if (Intersects) {
    const fat::Cursor tempOrigin = (scrX < 1 || scrY < 1)
                                     ? fat::Cursor {1, 1}
                                     : fat::Cursor {static_cast<uint32_t>(scrX), static_cast<uint32_t>(scrY)};
    auto              w = std::make_unique<TableWidget>(state.colWidths, state.rowHeights, tempOrigin);
    w->iid              = table.gridIID;

    const bool isFullyInside =
      scrX >= clipX && scrY >= clipY && tableEndX <= clipRight && tableEndY <= clipBottom;

    if (!isFullyInside)
      ClipWidgetToArea(*w, tempOrigin, scrX, scrY, clip);

    ApplyWidgetProps(*w, table.props);
    AddToFrame(std::move(w));
  }

  // Advance enclosing cursor / SameLine bookkeeping past the table's outer box.
  Frame::slCur        = {SaturatingAdd32(table.origin.x, totalW), table.origin.y};
  Frame::slCalled     = false;
  Frame::slCalledLast = table.savedChained;

  if (!table.savedChained) {
    Frame::cur = {table.origin.x, SaturatingAdd32(table.origin.y, totalH)};
  } else {
    const uint32_t bottom = SaturatingAdd32(table.origin.y, totalH);
    if (bottom > Frame::slCurRev.y)
      Frame::slCurRev.y = bottom;
    Frame::cur = Frame::slCurRev;
  }
}

fat::AnimationThread::AnimationThread(uint32_t intervalMs, std::function<void()> callback) {
  Start(intervalMs, std::move(callback));
}

fat::AnimationThread::~AnimationThread() {
  Stop();
}

void fat::AnimationThread::Start(uint32_t intervalMs, std::function<void()> callback) {
  Stop();

  if (intervalMs == 0 || !callback)
    return;

  running.store(true);
  worker = std::thread([this, intervalMs, cb = std::move(callback)]() {
    const auto interval = std::chrono::milliseconds(intervalMs);
    auto       next     = std::chrono::steady_clock::now() + interval;

    while (running.load() && !fat::StopRequested()) {
      std::unique_lock<std::mutex> lock(mtx);
      if (cv.wait_until(lock, next, [this]() { return !running.load() || fat::StopRequested(); }))
        break;
      lock.unlock();

      cb();
      next += interval;

      const auto now = std::chrono::steady_clock::now();
      if (next < now)
        next = now + interval;
    }

    running.store(false);
  });
}

void fat::AnimationThread::Stop() {
  {
    std::lock_guard<std::mutex> lock(mtx);
    running.store(false);
  }
  cv.notify_all();

  if (worker.joinable())
    worker.join();
}

bool fat::AnimationThread::IsRunning() const {
  return running.load();
}
