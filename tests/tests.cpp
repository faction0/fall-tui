// Tests for fall-tui.
//
// They run headless: instead of fat::Begin() (which asks the real terminal for
// its size) the frame state is set up by hand, and fat::End()'s output is
// captured by redirecting stdout. Start()/Stop() and the input thread are not
// covered here -- they need a real terminal, and the demo exercises them.

#include "../src/fall-tui-context.hpp"
#include "../src/fall-tui.hpp"
#include "../src/widgets/widgets.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <functional>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#ifdef _WIN32
  #include <io.h>
#else
  #include <unistd.h>
#endif

namespace {
  uint32_t failures = 0;
  uint32_t checks   = 0;

  void Check(bool ok, const char* expr, uint32_t line) {
    checks++;

    if (ok)
      return;

    failures++;
    std::printf("    FAIL (line %u) %s\n", line, expr);
  }

  template <typename A, typename B>
  void CheckEq(const A &Actual, const B &Expected, const char* expr, uint32_t line) {
    checks++;

    if (Actual == Expected)
      return;

    failures++;

    std::ostringstream os;
    os << Actual << " != " << Expected;
    std::printf("    FAIL (line %u) %s  ->  %s\n", line, expr, os.str().c_str());
  }

#define CHECK(expr) Check((expr), #expr, __LINE__)
#define CHECK_EQ(actual, expected) CheckEq((actual), (expected), #actual " == " #expected, __LINE__)

  // ---------------------------------------------------------------------------
  // Helpers
  // ---------------------------------------------------------------------------

  void Reset() {
    PopAllWindows();
    Frame::cur      = {1, 1};
    Frame::size     = {80, 24};
    Frame::lastSize = {80, 24};
    Frame::clip     = {0, 0, 0, 0};
    Frame::windows.clear();
    Frame::activeWindowID = 0;
    Frame::widgets.clear();
    Frame::oldWidgets.clear();
    Frame::inputs.clear();
    Frame::keyInputs.clear();
    Frame::hasFocusedTextInput = false;
    Frame::focusedTextInputID  = 0;
    Frame::activeWidgetID      = 0;
    Frame::pressedWidgetActive = false;
    Frame::pressedWidgetIID    = 0;
    Frame::slCalled            = false;
    Frame::slCalledLast        = false;
    Frame::slCur               = {0, 0};
    Frame::slCurRev            = {0, 0};
    Frame::beginPoint          = std::chrono::steady_clock::now();

    currentWidgetIID = 0;
    lastWidgetIID    = 0;
  }

  uint32_t WidgetCount() {
    return static_cast<uint32_t>(Frame::widgets.size());
  }

  const WidgetBase &Nth(uint32_t iid) {
    static const WidgetBase missing;

    const auto it = Frame::widgets.find(iid);

    if (it == Frame::widgets.end()) {
      failures++;
      std::printf("    FAIL missing widget #%u\n", iid);
      return missing;
    }

    return *it->second;
  }

  // Runs `fn` with stdout redirected to a temporary file and returns everything
  // that was written.
  std::string Capture(const std::function<void()> &fn) {
    std::cout.flush();
    std::fflush(stdout);

    FILE* tmp = std::tmpfile();

    if (tmp == nullptr)
      return {};

#ifdef _WIN32
    const int32_t STDOUT_FD = _fileno(stdout);
    const int32_t saved     = _dup(STDOUT_FD);
    _dup2(_fileno(tmp), STDOUT_FD);

    fn();

    std::cout.flush();
    std::fflush(stdout);
    _dup2(saved, STDOUT_FD);
    _close(saved);
#else
    const int32_t saved = dup(STDOUT_FILENO);
    dup2(fileno(tmp), STDOUT_FILENO);

    fn();

    std::cout.flush();
    std::fflush(stdout);
    dup2(saved, STDOUT_FILENO);
    close(saved);
#endif

    std::rewind(tmp);

    std::string out;
    char        buf[1'024];
    size_t      n;

    while ((n = std::fread(buf, 1, sizeof buf, tmp)) > 0) out.append(buf, n);

    std::fclose(tmp);

    return out;
  }

  // ---------------------------------------------------------------------------
  // Text
  // ---------------------------------------------------------------------------

  void TestText() {
    fat::Text("hello");

    const auto &t = Nth(0);

    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(t.a.x, 1u);
    CHECK_EQ(t.a.y, 1u);
    CHECK_EQ(t.a.w, 5u);
    CHECK_EQ(t.a.h, 1u);
    CHECK_EQ(t.str, std::string("hello"));

    // The cursor moves one row down, staying in the same column.
    CHECK_EQ(Frame::cur.x, 1u);
    CHECK_EQ(Frame::cur.y, 2u);

    fat::Text("world");

    const auto &W = Nth(1);
    CHECK_EQ(W.a.y, 2u);

    // Empty text still takes a row, but has no width.
    Reset();
    fat::Text("");
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Nth(0).a.w, 0u);
    CHECK_EQ(Frame::cur.y, 2u);

    // Past the frame edge: dropped, nothing added, cursor untouched.
    Reset();
    Frame::cur = {81, 1};
    fat::Text("x");
    CHECK_EQ(WidgetCount(), 0u);
    CHECK_EQ(Frame::cur.x, 81u);
    CHECK_EQ(Frame::cur.y, 1u);

    Reset();
    Frame::cur = {1, 25};
    fat::Text("x");
    CHECK_EQ(WidgetCount(), 0u);
    CHECK_EQ(Frame::cur.y, 25u);

    // The last row and column are still writable.
    Reset();
    Frame::cur = {80, 24};
    fat::Text("x");
    CHECK_EQ(WidgetCount(), 1u);

    // Exactly filling the frame is fine ...
    Reset();
    Frame::cur = {78, 1};
    fat::Text("abc");
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Frame::cur.y, 2u);

    // ... but crossing the right edge is dropped, cursor untouched.
    Reset();
    Frame::cur = {79, 1};
    fat::Text("abc");
    CHECK_EQ(WidgetCount(), 0u);
    CHECK_EQ(Frame::cur.x, 79u);
    CHECK_EQ(Frame::cur.y, 1u);

    // Width is measured in characters, not bytes, so multi-byte glyphs do not
    // leave invisible holes in the frame (which would erase the wrong columns).
    Reset();
    fat::Text("é");
    CHECK_EQ(Nth(0).a.w, 1u);
    CHECK_EQ(Frame::slCur.x, 2u);

    Reset();
    fat::Text("─");
    CHECK_EQ(Nth(0).a.w, 1u);

    Reset();
    fat::Text("aé─");
    CHECK_EQ(Nth(0).a.w, 3u);

    // Text keeps its columns when it has to grow downwards only.
    Reset();
    for (uint8_t i = 0; i < 20; i++) fat::Text("line " + std::to_string(i));

    CHECK_EQ(WidgetCount(), 20u);
    CHECK_EQ(Nth(19).a.y, 20u);
  }

  void TestTextClick() {
    // "hit" covers columns 4, 5 and 6.
    Reset();
    Frame::cur = {4, 6};
    Frame::inputs.push_back({5, 6, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Text("hit"), false);
    Frame::inputs.clear();
    Frame::cur       = {4, 6};
    currentWidgetIID = 0;
    Frame::inputs.push_back({5, 6, MouseAction_RELEASE});
    CHECK_EQ(fat::Text("hit"), true);

    // Pressing inside and releasing outside does not trigger a click.
    Reset();
    Frame::cur = {4, 6};
    Frame::inputs.push_back({5, 6, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({10, 6, MouseAction_RELEASE});
    CHECK_EQ(fat::Text("hit"), false);

    // Pressing outside and releasing inside does not trigger a click.
    Reset();
    Frame::cur = {4, 6};
    Frame::inputs.push_back({10, 6, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({5, 6, MouseAction_RELEASE});
    CHECK_EQ(fat::Text("hit"), false);

    Reset();
    Frame::cur = {4, 6};
    Frame::inputs.push_back({7, 6, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Text("hit"), false);

    Reset();
    Frame::cur = {4, 6};
    Frame::inputs.push_back({4, 6, MouseAction_RELEASE});
    CHECK_EQ(fat::Text("hit"), false);

    Reset();
    Frame::inputs.push_back({1, 1, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Text(""), false);
  }

  // ---------------------------------------------------------------------------
  // Rect
  // ---------------------------------------------------------------------------

  void TestRect() {
    fat::Rect({4, 2});

    const auto &r = Nth(0);

    // The area covers the borders, so a 4x2 interior is a 6x4 box.
    CHECK_EQ(r.a.x, 1u);
    CHECK_EQ(r.a.y, 1u);
    CHECK_EQ(r.a.w, 6u);
    CHECK_EQ(r.a.h, 4u);

    // Cursor lands on the row right below the box.
    CHECK_EQ(Frame::cur.y, r.a.y + r.a.h);
    CHECK_EQ(Frame::cur.y, 5u);

    CHECK_EQ(r.str.rfind("┌────┐", 0), 0u);
    CHECK(r.str.find("└────┘") != std::string::npos);

    // Zero sized interior is still a two by two box.
    Reset();
    fat::Rect({0, 0});
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(0).a.h, 2u);
    CHECK_EQ(Frame::cur.y, 3u);

    // Off frame: dropped.
    Reset();
    Frame::cur = {81, 1};
    fat::Rect({4, 2});
    CHECK_EQ(WidgetCount(), 0u);

    // Too tall for the remaining rows: dropped, cursor untouched.
    Reset();
    Frame::cur = {1, 23};
    fat::Rect({2, 1});
    CHECK_EQ(WidgetCount(), 0u);
    CHECK_EQ(Frame::cur.y, 23u);

    // Crossing the right edge: dropped.
    Reset();
    Frame::cur = {79, 1};
    fat::Rect({1, 1});
    CHECK_EQ(WidgetCount(), 0u);

    // Exactly frame sized is fine.
    Reset();
    fat::Rect({78, 22});
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Nth(0).a.w, 80u);
    CHECK_EQ(Nth(0).a.h, 24u);

    // Absurd interiors are refused before the constructor can loop over them.
    Reset();
    fat::Rect({1'000, 1'000});
    CHECK_EQ(WidgetCount(), 0u);

    // Highlighted box keeps its area when the interior grows.
    Reset();
    fat::Rect({20, 5});
    CHECK_EQ(Nth(0).a.w, 22u);
    CHECK_EQ(Nth(0).a.h, 7u);
    CHECK_EQ(Frame::cur.y, 8u);
    CHECK_EQ(Frame::slCur.y, 1u);
  }

  void TestRectClick() {
    Reset();
    Frame::inputs.push_back({1, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({1, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Rect({4, 2}), true);

    Reset();
    Frame::inputs.push_back({6, 4, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({6, 4, MouseAction_RELEASE});
    CHECK_EQ(fat::Rect({4, 2}), true);

    Reset();
    Frame::inputs.push_back({7, 4, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Rect({4, 2}), false);

    Reset();
    Frame::inputs.push_back({3, 5, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Rect({4, 2}), false);
  }

  // ---------------------------------------------------------------------------
  // Button
  // ---------------------------------------------------------------------------

  void TestButton() {
    fat::Button("dec");

    const auto &b = Nth(0);

    // Interior is label width + 2 padding cells, plus the two borders.
    CHECK_EQ(b.a.w, 7u);
    CHECK_EQ(b.a.h, 3u);
    CHECK_EQ(b.a.x, 1u);
    CHECK_EQ(b.a.y, 1u);

    // Label is centred by the widget itself.
    CHECK(b.str.find(" dec ") != std::string::npos);

    // Three rows tall: the cursor ends directly below the box.
    CHECK_EQ(Frame::cur.y, 4u);
    CHECK_EQ(Frame::cur.y, b.a.y + b.a.h);

    // The box is only borrowed for its glyphs, so the button itself uses one id
    // and the next widget gets the next one (no gaps in the id sequence).
    Reset();
    fat::Button("dec");
    fat::Text("next");
    CHECK_EQ(WidgetCount(), 2u);
    CHECK_EQ(Frame::widgets.count(1), 1u);
    CHECK_EQ(Nth(1).a.y, 4u);

    Reset();
    fat::Button("reset");
    CHECK(Nth(0).str.find(" reset ") != std::string::npos);

    Reset();
    fat::Button("overview");
    CHECK(Nth(0).str.find(" overview ") != std::string::npos);
    CHECK_EQ(Nth(0).a.w, 12u);

    // Longer labels widen the box instead of overflowing the border.
    Reset();
    fat::Button("a long label");
    CHECK_EQ(Nth(0).a.w, 16u);
    CHECK(Nth(0).str.find(" a long label ") != std::string::npos);

    // Centring counts characters, so a UTF-8 label is padded correctly.
    Reset();
    fat::Button("é");
    CHECK_EQ(Nth(0).a.w, 5u);
    CHECK(Nth(0).str.find(" é ") != std::string::npos);

    // Empty label is a blank box of the minimum width.
    Reset();
    fat::Button("");
    CHECK_EQ(Nth(0).a.w, 4u);
    CHECK_EQ(Nth(0).str.substr(Nth(0).str.size() - 2), std::string(2, ' '));

    // Off frame: dropped.
    Reset();
    Frame::cur = {81, 1};
    fat::Button("x");
    CHECK_EQ(WidgetCount(), 0u);

    // The box touches the last row when it starts at row 22, but not row 23.
    Reset();
    Frame::cur = {1, 22};
    fat::Button("x");
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Nth(0).a.y + Nth(0).a.h, 25u);

    Reset();
    Frame::cur = {1, 23};
    fat::Button("x");
    CHECK_EQ(WidgetCount(), 0u);
    CHECK_EQ(Frame::cur.y, 23u);

    // Exactly 80 cells wide fits; one more cell does not.
    Reset();
    fat::Button(std::string(76, 'x'));
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Nth(0).a.w, 80u);

    Reset();
    fat::Button(std::string(77, 'x'));
    CHECK_EQ(WidgetCount(), 0u);

    // A label wider than the frame is refused before any width arithmetic.
    Reset();
    fat::Button(std::string(200, 'x'));
    CHECK_EQ(WidgetCount(), 0u);
  }

  void TestButtonClick() {
    // The whole box is clickable, not just the label.
    Reset();
    Frame::inputs.push_back({5, 2, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Button("dec"), false);
    Frame::inputs.clear();
    Frame::cur       = {1, 1};
    currentWidgetIID = 0;
    Frame::inputs.push_back({5, 2, MouseAction_RELEASE});
    CHECK_EQ(fat::Button("dec"), true);

    Reset();
    Frame::inputs.push_back({1, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({1, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Button("dec"), true);

    Reset();
    Frame::inputs.push_back({13, 2, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Button("dec"), false);

    Reset();
    Frame::inputs.push_back({1, 4, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Button("dec"), false);
  }

  // ---------------------------------------------------------------------------
  // Checkbox
  // ---------------------------------------------------------------------------

  void TestCheckbox() {
    bool checked = false;
    CHECK_EQ(fat::Checkbox("opt", &checked), false);
    CHECK_EQ(checked, false);

    const auto &c = Nth(0);
    CHECK_EQ(c.a.x, 1u);
    CHECK_EQ(c.a.y, 1u);
    CHECK_EQ(c.a.w, 7u);  // "[ ] opt"
    CHECK_EQ(c.a.h, 1u);
    CHECK_EQ(c.str, "[ ] opt");
    CHECK_EQ(Frame::cur.y, 2u);

    // Checked state renders [x].
    Reset();
    checked = true;
    CHECK_EQ(fat::Checkbox("opt", &checked), false);
    CHECK_EQ(Nth(0).str, "[x] opt");

    // Empty label omits the trailing space.
    Reset();
    checked = false;
    fat::Checkbox("", &checked);
    CHECK_EQ(Nth(0).a.w, 3u);
    CHECK_EQ(Nth(0).str, "[ ]");

    // Null pointer is handled safely.
    Reset();
    CHECK_EQ(fat::Checkbox("null", nullptr), false);
    CHECK_EQ(Nth(0).str, "[ ] null");
  }

  void TestCheckboxClick() {
    // Clicking the box toggles false -> true and updates the glyph immediately.
    bool checked = false;
    Frame::inputs.push_back({2, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({2, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Checkbox("opt", &checked), true);
    CHECK_EQ(checked, true);
    CHECK_EQ(Nth(0).str, "[x] opt");

    // Clicking the label also toggles true -> false.
    Reset();
    Frame::inputs.push_back({7, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({7, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Checkbox("opt", &checked), true);
    CHECK_EQ(checked, false);
    CHECK_EQ(Nth(0).str, "[ ] opt");

    // Clicking outside does not toggle.
    Reset();
    Frame::inputs.push_back({8, 1, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Checkbox("opt", &checked), false);
    CHECK_EQ(checked, false);

    Reset();
    Frame::inputs.push_back({2, 2, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Checkbox("opt", &checked), false);
    CHECK_EQ(checked, false);
  }

  // ---------------------------------------------------------------------------
  // SameLine
  // ---------------------------------------------------------------------------

  void TestSameLine() {
    // Sits immediately right of the previous widget, no gap.
    fat::Text("a");
    fat::SameLine();
    fat::Text("bb");
    fat::Text("c");

    CHECK_EQ(WidgetCount(), 3u);
    CHECK_EQ(Nth(1).a.x, 2u);
    CHECK_EQ(Nth(1).a.y, 1u);

    // The chain ends and the next widget returns to the left column.
    CHECK_EQ(Nth(2).a.x, 1u);
    CHECK_EQ(Nth(2).a.y, 2u);

    // Chains can be any depth.
    Reset();
    fat::Text("a");
    fat::SameLine();
    fat::Text("b");
    fat::SameLine();
    fat::Text("c");
    fat::Text("d");

    CHECK_EQ(Nth(1).a.x, 2u);
    CHECK_EQ(Nth(2).a.x, 3u);
    CHECK_EQ(Nth(2).a.y, 1u);
    CHECK_EQ(Nth(3).a.x, 1u);
    CHECK_EQ(Nth(3).a.y, 2u);

    // Buttons chain off their full box, borders included.
    Reset();
    fat::Button("dec");
    fat::SameLine();
    fat::Text("next");
    CHECK_EQ(Nth(1).a.x, 8u);
    CHECK_EQ(Nth(1).a.y, 1u);

    // The row below a chain starts under the tallest widget of the chain.
    Reset();
    fat::Rect({4, 2});
    fat::SameLine();
    fat::Text("r");
    fat::Text("after");

    CHECK_EQ(Nth(1).a.x, 7u);
    CHECK_EQ(Nth(1).a.y, 1u);
    CHECK_EQ(Nth(2).a.x, 1u);
    CHECK_EQ(Nth(2).a.y, 5u);

    // SameLine() with nothing placed yet is ignored.
    Reset();
    fat::SameLine();
    fat::Text("first");
    CHECK_EQ(Nth(0).a.x, 1u);
    CHECK_EQ(Nth(0).a.y, 1u);

    // Calling it twice in a row is the same as calling it once.
    Reset();
    fat::Text("a");
    fat::SameLine();
    fat::SameLine();
    fat::Text("b");
    CHECK_EQ(Nth(1).a.x, 2u);

    // An explicit SetCursor() wins over a pending chain.
    Reset();
    fat::Text("a");
    fat::SameLine();
    fat::SetCursor({1, 10});
    fat::Text("b");
    CHECK_EQ(Nth(1).a.x, 1u);
    CHECK_EQ(Nth(1).a.y, 10u);

    // A chained widget that would land outside the frame is dropped, and the
    // widget it was chained from is untouched. Dropping ends the chain, so the
    // next widget goes back to the regular cursor instead of being dropped too.
    Reset();
    fat::Text(std::string(40, 'a'));
    fat::SameLine();
    fat::Text(std::string(40, 'b'));  // exactly fills columns 41..80
    CHECK_EQ(WidgetCount(), 2u);
    CHECK_EQ(Nth(1).a.x, 41u);

    fat::SameLine();
    fat::Text("c");  // would start at column 81
    CHECK_EQ(WidgetCount(), 2u);

    fat::Text("next");
    CHECK_EQ(WidgetCount(), 3u);
    CHECK_EQ(Nth(2).a.x, 1u);
    CHECK_EQ(Nth(2).a.y, 2u);
    CHECK_EQ(Nth(2).str, std::string("next"));

    // Same when the chain starts at the left edge but the next widget is too
    // tall for the rows that are left.
    Reset();
    Frame::cur = {1, 23};
    fat::Text("bottom");
    fat::SameLine();
    fat::Button("no");  // three rows tall, only rows 23 and 24 left
    CHECK_EQ(WidgetCount(), 1u);

    fat::Text("after");
    CHECK_EQ(WidgetCount(), 2u);
    CHECK_EQ(Nth(1).a.x, 1u);
    CHECK_EQ(Nth(1).a.y, 24u);

    // A gigantic label cannot poison the chain either: it is dropped, and the
    // next widget goes back to the regular cursor.
    Reset();
    fat::Text("a");
    fat::SameLine();
    fat::Button(std::string(200, 'x'));
    CHECK_EQ(WidgetCount(), 1u);

    fat::Text("after");
    CHECK_EQ(WidgetCount(), 2u);
    CHECK_EQ(Nth(1).a.x, 1u);
    CHECK_EQ(Nth(1).a.y, 2u);
  }

  // ---------------------------------------------------------------------------
  // Widget change detection (drives the repaint logic)
  // ---------------------------------------------------------------------------

  void TestDifferent() {
    // Two widgets with the same text and position.
    Frame::cur = {1, 1};
    TextWidget a("same");
    Frame::cur = {1, 1};
    TextWidget b("same");
    Frame::cur = {1, 1};
    TextWidget c("other");
    Frame::cur = {1, 5};
    TextWidget d("same");

    CHECK_EQ(a.Different(&b), false);
    CHECK_EQ(a.Different(&c), true);
    CHECK_EQ(a.Different(&d), true);

    Frame::cur = {1, 1};
    ButtonWidget e("one");
    Frame::cur = {1, 1};
    ButtonWidget f("one");
    Frame::cur = {1, 1};
    ButtonWidget g("two");

    CHECK_EQ(e.Different(&f), false);
    CHECK_EQ(e.Different(&g), true);

    Frame::cur = {1, 1};
    RectWidget H({2, 1});
    Frame::cur = {1, 1};
    RectWidget i({2, 1});
    Frame::cur = {1, 9};
    RectWidget j({2, 1});

    CHECK_EQ(H.Different(&i), false);
    CHECK_EQ(H.Different(&j), true);
  }

  // ---------------------------------------------------------------------------
  // Frame rendering: fat::End() diffing
  // ---------------------------------------------------------------------------

  void TestFrameDiff() {
    // Draw one frame at the top left and return what End() printed.
    auto frame = [](const std::function<void()> &draw) {
      Frame::cur       = {1, 1};
      currentWidgetIID = 0;
      draw();
      return Capture([] { fat::End(); });
    };

    const auto first = frame([] { fat::Text("hello"); });
    CHECK(first.find("\033[1;1Hhello") != std::string::npos);

    // Nothing changed: no widget is reprinted.
    const auto second = frame([] { fat::Text("hello"); });
    CHECK(second.find("hello") == std::string::npos);

    // Text changed: the old 5 cells are erased and the new text drawn.
    const auto third = frame([] { fat::Text("bye"); });
    CHECK(third.find("\033[5X") != std::string::npos);
    CHECK(third.find("bye") != std::string::npos);

    // Widget gone: erased, nothing redrawn.
    const auto fourth = frame([] {});
    CHECK(fourth.find("\033[3X") != std::string::npos);
    CHECK(fourth.find("bye") == std::string::npos);

    // A widget that moved is erased where it was and drawn where it is.
    Reset();
    Frame::cur = {1, 1};
    fat::Text("moved");
    Capture([] { fat::End(); });

    const auto moved = frame([] {
      fat::SetCursor({10, 5});
      fat::Text("moved");
    });
    CHECK(moved.find("\033[5X") != std::string::npos);
    CHECK(moved.find("\033[5;10Hmoved") != std::string::npos);

    // Terminal resize clears the screen and repaints everything.
    Reset();
    Frame::cur = {1, 1};
    fat::Text("hello");
    Frame::size        = {30, 8};
    const auto resized = Capture([] { fat::End(); });
    CHECK(resized.find("\033[2J") != std::string::npos);
    CHECK(resized.find("hello") != std::string::npos);

    // Multiple widgets in one frame are all drawn.
    Reset();
    Frame::cur = {1, 1};
    fat::Text("one");
    fat::SameLine();
    fat::Text("two");
    const auto pair = Capture([] { fat::End(); });
    CHECK(pair.find("\033[1;1Hone") != std::string::npos);
    CHECK(pair.find("\033[1;4Htwo") != std::string::npos);
  }

  // ---------------------------------------------------------------------------
  // Helpers and terminal API
  // ---------------------------------------------------------------------------

  void TestEscapeHelpers() {
    CHECK_EQ(VT_CUR_POS(3, 5), std::string("\033[5;3H"));
    CHECK_EQ(VT_CUR_COL(2), std::string("\033[2G"));
    CHECK_EQ(VT_CUR_ROW(7), std::string("\033[7d"));
    CHECK_EQ(VT_ERASE_RIGHT(4), std::string("\033[4X"));
    CHECK_EQ(VT_CUR_MOVE_RIGHT(6), std::string("\033[6C"));
  }

  void TestStringSizes() {
    const auto ascii = StringSizes("abc");
    CHECK_EQ(ascii[0], 3u);
    CHECK_EQ(ascii[1], 3u);

    // Two byte and three byte glyphs are one character each.
    const auto two = StringSizes("é");
    CHECK_EQ(two[0], 2u);
    CHECK_EQ(two[1], 1u);

    const auto three = StringSizes("─");
    CHECK_EQ(three[0], 3u);
    CHECK_EQ(three[1], 1u);

    // A sequence cut off at the end of the string is not counted.
    const auto cut = StringSizes("a\xC3");
    CHECK_EQ(cut[0], 1u);
    CHECK_EQ(cut[1], 1u);

    const auto limitedChars = StringSizes("abcdef", 2);
    CHECK_EQ(limitedChars[0], 2u);
    CHECK_EQ(limitedChars[1], 2u);

    const auto limitedBytes = StringSizes("abcdef", 0, 3);
    CHECK_EQ(limitedBytes[0], 3u);
    CHECK_EQ(limitedBytes[1], 3u);

    // Neither limit given means "no limit".
    const auto unlimited = StringSizes("abcdef", 0, 0);
    CHECK_EQ(unlimited[0], 6u);
    CHECK_EQ(unlimited[1], 6u);

    const auto empty = StringSizes("");
    CHECK_EQ(empty[0], 0u);
    CHECK_EQ(empty[1], 0u);

    // Four byte emoji glyphs take two terminal cells.
    const auto four = StringSizes("😀");
    CHECK_EQ(four[0], 4u);
    CHECK_EQ(four[1], 2u);

    // A byte limit that falls inside a glyph stops before it.
    const auto midglyph = StringSizes("aé", 0, 2);
    CHECK_EQ(midglyph[0], 1u);
    CHECK_EQ(midglyph[1], 1u);
  }

  void TestFrameApi() {
    Frame::size     = {80, 24};
    const auto size = fat::GetFrameSize();
    CHECK_EQ(size.w, 80u);
    CHECK_EQ(size.h, 24u);

    fat::SetCursor({7, 3});
    const auto pos = fat::GetCursor();
    CHECK_EQ(pos.x, 7u);
    CHECK_EQ(pos.y, 3u);

    // Begin() resets the cursor each frame; SetCursor is absolute.
    fat::SetCursor({1, 24});
    CHECK_EQ(fat::GetCursor().y, 24u);
  }

  void TestElapsed() {
    Frame::beginPoint = std::chrono::steady_clock::now() - std::chrono::milliseconds(30);

    CHECK(fat::ElapsedSinceBegin() >= 30u);
    CHECK(fat::ElapsedSinceBegin(true) >= 30'000u);
  }

  // Sets a one way flag, so it goes last.
  void TestStopFlag() {
    CHECK_EQ(fat::StopRequested(), false);
    fat::RequestStop();
    CHECK_EQ(fat::StopRequested(), true);
  }

  void TestSameLineUnicode() {
    // 2-byte UTF-8 precomposed Latin: "café" (5 bytes, 4 cells).
    Reset();
    fat::Text("caf\xC3\xA9");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 4u);
    CHECK_EQ(Nth(1).a.x, 5u);

    // 3-byte UTF-8 narrow symbols: "→←" (6 bytes, 2 cells).
    Reset();
    fat::Text("\xE2\x86\x92\xE2\x86\x90");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // 3-byte UTF-8 CJK wide characters: "漢字" (6 bytes, 4 cells).
    Reset();
    fat::Text("\xE6\xBC\xA2\xE5\xAD\x97");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 4u);
    CHECK_EQ(Nth(1).a.x, 5u);

    // 4-byte UTF-8 emoji: "😀" (4 bytes, 2 cells).
    Reset();
    fat::Text("\xF0\x9F\x98\x80");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // Combining mark (NFD decomposed "é"): "e\xCC\x81" (3 bytes, 1 cell).
    Reset();
    fat::Text("e\xCC\x81");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 1u);
    CHECK_EQ(Nth(1).a.x, 2u);

    // Emoji with variation selector VS16: "❤️" (6 bytes, 2 cells).
    Reset();
    fat::Text("\xE2\x9D\xA4\xEF\xB8\x8F");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // ZWJ emoji sequence: "👨‍💻" (11 bytes, 2 cells).
    Reset();
    fat::Text("\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x92\xBB");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // Regional indicator flag: "🇨🇱" (8 bytes, 2 cells).
    Reset();
    fat::Text("\xF0\x9F\x87\xA8\xF0\x9F\x87\xB1");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // Zero-width space between ASCII letters: "a\xE2\x80\x8B""b" (5 bytes, 2 cells).
    Reset();
    fat::Text("a\xE2\x80\x8B"
              "b");
    fat::SameLine();
    fat::Text("x");
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);

    // Mixed widgets chained on one line with Unicode labels.
    Reset();
    bool checked = false;
    fat::Text("\xF0\x9F\x98\x80");  // width 2 -> x=1..2
    fat::SameLine();
    fat::Button("caf\xC3\xA9");  // label 4, MININTERIOR=10 -> box w=12 -> x=3..14
    fat::SameLine();
    fat::Checkbox("\xE6\xBC\xA2", &checked);  // "[ ] " (4) + wide "漢" (2) = 6 -> x=15..20
    fat::SameLine();
    fat::Text("!");  // x=21
    CHECK_EQ(Nth(0).a.x, 1u);
    CHECK_EQ(Nth(0).a.w, 2u);
    CHECK_EQ(Nth(1).a.x, 3u);
    CHECK_EQ(Nth(1).a.w, 8u);
    CHECK_EQ(Nth(2).a.x, 11u);
    CHECK_EQ(Nth(2).a.w, 6u);
    CHECK_EQ(Nth(3).a.x, 17u);
  }

  // ---------------------------------------------------------------------------
  // Runner
  // ---------------------------------------------------------------------------

  // ---------------------------------------------------------------------------
  // Implicit root window & scrolling
  // ---------------------------------------------------------------------------

  void TestRootWindow() {
    Frame::size     = {40, 10};
    Frame::lastSize = {40, 10};

    PushRootWindow();
    CHECK_EQ(CurrentWindowID(), ROOT_WIN_ID);
    CHECK_EQ(Frame::clip.x, 1u);
    CHECK_EQ(Frame::clip.y, 1u);
    CHECK_EQ(Frame::clip.w, 40u);
    CHECK_EQ(Frame::clip.h, 10u);

    // EndWindow() must never pop the implicit root window.
    fat::EndWindow();
    CHECK_EQ(CurrentWindowID(), ROOT_WIN_ID);

    // Root window is borderless: placing text creates exactly one widget at (1, 1).
    fat::Text("root item");
    CHECK_EQ(WidgetCount(), 1u);
    CHECK_EQ(Nth(0).a.x, 1u);
    CHECK_EQ(Nth(0).a.y, 1u);

    // End() pops the root window and records its measured content height.
    Capture([] { fat::End(); });
    CHECK_EQ(CurrentWindowID(), 0u);
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].contentH, 1u);
  }

  void TestRootScroll() {
    Frame::size     = {30, 3};
    Frame::lastSize = {30, 3};

    auto drawFrame = [&]() {
      currentWidgetIID = 0;
      RouteFrameInputs();
      PushRootWindow();
      bool clicked[6] = {};
      for (uint8_t i = 0; i < 6; i++) clicked[i] = fat::Text("row " + std::to_string(i));
      Capture([] { fat::End(); });
      return std::array<bool, 6> {clicked[0], clicked[1], clicked[2], clicked[3], clicked[4], clicked[5]};
    };

    // Initial frame: only rows 0..2 fit in height 3; rows 3..5 are clipped out.
    drawFrame();
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].contentH, 6u);
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 0);
    CHECK_EQ(Frame::oldWidgets.size(), 3u);

    // Clicking a visible row (row 1 at screen y=2) works.
    Frame::inputs.push_back({1, 2, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({1, 2, MouseAction_RELEASE});
    auto hit1 = drawFrame();
    CHECK(hit1[1]);
    CHECK(!hit1[0] && !hit1[3]);

    // Scroll down by 2 rows via mouse wheel on root window.
    Frame::inputs.push_back({5, 2, MouseAction_SCROLLDOWN});
    Frame::inputs.push_back({5, 2, MouseAction_SCROLLDOWN});
    drawFrame();
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 2);
    CHECK_EQ(Frame::oldWidgets.size(), 3u);

    // After scrolling down 2 rows, row 2 is at screen y=1, row 3 at y=2, row 4 at y=3.
    // Clicking screen y=2 must hit row 3 (not row 1, which is scrolled out).
    Frame::inputs.push_back({1, 2, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({1, 2, MouseAction_RELEASE});
    auto hit2 = drawFrame();
    CHECK(!hit2[1]);
    CHECK(hit2[3]);

    // Scrolling far past the bottom clamps to contentH - viewport.h = 6 - 3 = 3.
    for (uint8_t i = 0; i < 10; i++) Frame::inputs.push_back({5, 2, MouseAction_SCROLLDOWN});
    drawFrame();
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 3);

    // Scrolling far past the top clamps to 0.
    for (uint8_t i = 0; i < 10; i++) Frame::inputs.push_back({5, 2, MouseAction_SCROLLUP});
    drawFrame();
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 0);
  }

  void TestWindowScroll() {
    const uint32_t max = std::numeric_limits<uint32_t>::max();
    CHECK_EQ(MulDivRound(max, max, max), max);
    CHECK_EQ(MulDivRound(max - 1, max - 1, max), max - 2);
    CHECK_EQ(ScrollbarThumbLen(max - 1, max), max - 2);
    CHECK_EQ(ScrollbarThumbStart(max - 1, max, 1), 1u);

    const int32_t minvalue = std::numeric_limits<int32_t>::min();
    const int32_t maxvalue = std::numeric_limits<int32_t>::max();
    int32_t       minValue = minvalue;
    SliderWidget  minSlider(1, &minValue, minvalue, maxvalue, 4);
    CHECK_EQ(minSlider.str, "[#-]");
    int32_t      maxValue = maxvalue;
    SliderWidget maxSlider(2, &maxValue, minvalue, maxvalue, 4);
    CHECK_EQ(maxSlider.str, "[-#]");

    Frame::size     = {40, 12};
    Frame::lastSize = {40, 12};

    const uint32_t winID     = 42;
    auto           drawFrame = [&]() {
      currentWidgetIID = 0;
      RouteFrameInputs();
      PushRootWindow();

      // Put an item in the root window to confirm wheel routing targets
      // the floating window under the cursor instead of the root window.
      fat::Text("root 0");
      fat::SetCursor({10, 2});

      bool clicked[5] = {};
      if (fat::BeginWindow(winID, "ScrollWin", {12, 2})) {
        for (uint8_t i = 0; i < 5; i++) clicked[i] = fat::Text("item " + std::to_string(i));
        fat::EndWindow();
      }

      Capture([] { fat::End(); });
      return std::array<bool, 5> {clicked[0], clicked[1], clicked[2], clicked[3], clicked[4]};
    };

    // Initial frame: window placed at (10, 2), interior is x=[11..22], y=[3..4].
    drawFrame();
    CHECK_EQ(Frame::windows[winID].contentH, 5u);
    CHECK_EQ(Frame::windows[winID].scrollY, 0);
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 0);

    // Scroll down inside the floating window (col=12, row=3).
    Frame::inputs.push_back({12, 3, MouseAction_SCROLLDOWN});
    Frame::inputs.push_back({12, 3, MouseAction_SCROLLDOWN});
    drawFrame();
    CHECK_EQ(Frame::windows[winID].scrollY, 2);
    CHECK_EQ(Frame::windows[ROOT_WIN_ID].scrollY, 0);

    // Now item 2 is at screen y=3 and item 3 is at screen y=4.
    // Clicking (11, 4) hits item 3; item 0 and 1 are scrolled out and unclickable.
    Frame::inputs.push_back({11, 4, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({11, 4, MouseAction_RELEASE});
    auto hit = drawFrame();
    CHECK(!hit[0] && !hit[1]);
    CHECK(hit[3]);

    // Clicking on row 2 (the title bar, outside the interior) cannot hit scrolled-out items.
    Frame::inputs.push_back({11, 2, MouseAction_LEFTPRESS});
    auto hitBorder = drawFrame();
    CHECK(!hitBorder[0] && !hitBorder[1] && !hitBorder[2] && !hitBorder[3] && !hitBorder[4]);
  }

  void TestWindowScrollbar() {
    Frame::size     = {40, 14};
    Frame::lastSize = {40, 14};

    const uint32_t winID = 99;
    const char*    track = "\xE2\x96\x91";
    const char*    thumb = "\xE2\x96\x88";

    auto drawFrame = [&](uint32_t itemCount) {
      currentWidgetIID = 0;
      RouteFrameInputs();
      PushRootWindow();
      fat::SetCursor({5, 2});
      if (fat::BeginWindow(winID, "SBWin", {14, 5})) {
        for (uint32_t i = 0; i < itemCount; i++) fat::Text("line " + std::to_string(i));
        fat::EndWindow();
      }
      Capture([] { fat::End(); });
    };

    // Content fits inside viewport (5 <= 5): no scrollbar glyphs.
    drawFrame(4);
    drawFrame(4);
    CHECK(Frame::oldWidgets.at(0)->str.find(track) == std::string::npos);
    CHECK(Frame::oldWidgets.at(0)->str.find(thumb) == std::string::npos);

    // Content overflows viewport (15 > 5): scrollbar appears on right border.
    drawFrame(15);
    drawFrame(15);
    CHECK(Frame::oldWidgets.at(0)->str.find(track) != std::string::npos);
    CHECK(Frame::oldWidgets.at(0)->str.find(thumb) != std::string::npos);
    CHECK_EQ(Frame::windows[winID].scrollY, 0);

    // Clicking the bottom of the scrollbar track (col = 5 + 14 + 1 = 20, row = 2 + 5 = 7) jumps to bottom.
    Frame::inputs.push_back({20, 7, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({20, 7, MouseAction_RELEASE});
    drawFrame(15);
    CHECK_EQ(Frame::windows[winID].scrollY, 10);
    CHECK_EQ(Frame::windows[winID].scrolling, false);

    // Clicking the top of the scrollbar track (col = 20, row = 3) jumps back to top.
    Frame::inputs.push_back({20, 3, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({20, 3, MouseAction_RELEASE});
    drawFrame(15);
    CHECK_EQ(Frame::windows[winID].scrollY, 0);

    // Dragging down along the scrollbar scrolls interactively and stops on release.
    Frame::inputs.push_back({20, 3, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({20, 5, MouseAction_LEFTDRAG});
    drawFrame(15);
    CHECK(Frame::windows[winID].scrollY > 0 && Frame::windows[winID].scrollY < 10);
    CHECK_EQ(Frame::windows[winID].scrolling, true);

    Frame::inputs.push_back({20, 7, MouseAction_RELEASE});
    drawFrame(15);
    CHECK_EQ(Frame::windows[winID].scrolling, false);
  }

  void TestPartialClipping() {
    Frame::size     = {40, 12};
    Frame::lastSize = {40, 12};

    const uint32_t winID = 105;
    const char*    TL    = "\xE2\x94\x8C";  // ┌
    const char*    BL    = "\xE2\x94\x94";  // └

    auto drawBtnFrame = [&](fat::Size winSize, bool &btnClicked) {
      currentWidgetIID = 0;
      RouteFrameInputs();
      PushRootWindow();
      fat::SetCursor({5, 2});
      btnClicked = false;
      if (fat::BeginWindow(winID, "Clip", winSize)) {
        btnClicked = fat::Button("dec");
        fat::EndWindow();
      }
      Capture([] { fat::End(); });
    };

    // Window interior height is 2, Button height is 3 -> top 2 rows visible, bottom row clipped.
    bool clicked = false;
    drawBtnFrame({20, 2}, clicked);
    CHECK_EQ(Frame::oldWidgets.size(), 2u);  // window + clipped button
    const auto &bottomClipped = *Frame::oldWidgets.at(1);
    CHECK_EQ(bottomClipped.a.x, 6u);
    CHECK_EQ(bottomClipped.a.y, 3u);
    CHECK_EQ(bottomClipped.a.w, 7u);
    CHECK_EQ(bottomClipped.a.h, 2u);
    CHECK(bottomClipped.str.find(TL) != std::string::npos);
    CHECK(bottomClipped.str.find("dec") != std::string::npos);
    CHECK(bottomClipped.str.find(BL) == std::string::npos);

    // Pressing and releasing on visible row 2 (y=4) triggers the button.
    Frame::inputs.push_back({10, 4, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({10, 4, MouseAction_RELEASE});
    drawBtnFrame({20, 2}, clicked);
    CHECK_EQ(clicked, true);

    // Pressing and releasing on the clipped-out row (y=5, window bottom border) does not trigger.
    Frame::inputs.push_back({10, 5, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({10, 5, MouseAction_RELEASE});
    drawBtnFrame({20, 2}, clicked);
    CHECK_EQ(clicked, false);

    // Scroll down by 1 -> top row clipped out, middle label and bottom border visible.
    Frame::windows[winID].scrollY = 1;
    drawBtnFrame({20, 2}, clicked);
    CHECK_EQ(Frame::oldWidgets.size(), 2u);
    const auto &topClipped = *Frame::oldWidgets.at(1);
    CHECK_EQ(topClipped.a.y, 3u);
    CHECK_EQ(topClipped.a.h, 2u);
    CHECK(topClipped.str.find(TL) == std::string::npos);
    CHECK(topClipped.str.find("dec") != std::string::npos);
    CHECK(topClipped.str.find(BL) != std::string::npos);

    // Horizontal clipping: narrow window (interior w=6) clips the 12-cell button.
    Frame::windows[winID].scrollY = 0;
    drawBtnFrame({6, 2}, clicked);
    CHECK_EQ(Frame::oldWidgets.at(1)->a.w, 6u);
    CHECK_EQ(Frame::oldWidgets.at(1)->a.h, 2u);
  }

  void TestTable() {
    // Empty table produces no widget and returns false.
    CHECK_EQ(fat::Table({}, {}), false);
    CHECK_EQ(WidgetCount(), 0u);

    // Table with headers and 2 rows.
    // Col widths: "Name" -> 4, "Val" -> 3 (row "100" also 3).
    // Total width: 1 + (4 + 3) + (3 + 3) = 14.
    // Total height: top(1) + header(1) + sep(1) + rows(2) + bottom(1) = 6.
    CHECK_EQ(fat::Table(
               {
                 "Name",
                 "Val"
    },
               {{"a", "1"}, {"b", "100"}}),
             false);
    CHECK_EQ(WidgetCount(), 1u);
    const auto &t = Nth(0);
    CHECK_EQ(t.a.x, 1u);
    CHECK_EQ(t.a.y, 1u);
    CHECK_EQ(t.a.w, 14u);
    CHECK_EQ(t.a.h, 6u);
    CHECK(t.str.find("Name") != std::string::npos);
    CHECK(t.str.find("100") != std::string::npos);
    CHECK(t.str.find("\xE2\x94\xBC") != std::string::npos);  // ┼ header separator
    CHECK_EQ(Frame::cur.y, 1u);                              // cursor unchanged without open window

    // Headerless table omits header and separator rows: top(1) + rows(2) + bottom(1) = 4.
    Reset();
    fat::Table(
      {
    },
      {{"x", "y"}, {"z", "w"}});
    CHECK_EQ(Nth(0).a.h, 4u);
    CHECK(Nth(0).str.find("\xE2\x94\xBC") == std::string::npos);

    // Click-and-release inside the table returns true; press alone returns false.
    Reset();
    Frame::inputs.push_back({3, 2, MouseAction_LEFTPRESS});
    CHECK_EQ(fat::Table(
               {
                 "Name",
                 "Val"
    },
               {{"a", "1"}}),
             false);
    Frame::inputs.clear();
    Frame::cur       = {1, 1};
    currentWidgetIID = 0;
    Frame::inputs.push_back({3, 2, MouseAction_RELEASE});
    CHECK_EQ(fat::Table(
               {
                 "Name",
                 "Val"
    },
               {{"a", "1"}}),
             true);

    // Inside a window, Table advances the content cursor past its full height.
    Reset();
    Frame::size      = {40, 20};
    Frame::lastSize  = {40, 20};
    currentWidgetIID = 0;
    PushRootWindow();
    fat::Table({"Col"}, {{"r1"}, {"r2"}});
    CHECK_EQ(Frame::cur.y, 7u);  // 1 + height(6)
    PopAllWindows();
  }

  void TestWidgetProperties() {
    // Custom key-value properties and tag are stored on the widget.
    fat::Properties customProps;
    customProps.id      = 77;
    customProps.bold    = true;
    customProps.fgColor = {255, 128, 64};
    customProps.bgColor = {10, 20, 30};
    fat::Button("Save", customProps);

    const auto &b = Nth(0);
    CHECK_EQ(b.props.id, 77u);
    CHECK_EQ(b.props.bold, true);
    CHECK((b.props.fgColor == fat::Color {255, 128, 64}));
    CHECK((b.props.bgColor == fat::Color {10, 20, 30}));
    CHECK(b.str.find("\033[1;38;2;255;128;64;48;2;10;20;30m") == 0u);
    CHECK(b.str.find("\033[0m") != std::string::npos);

    // Disabled widgets ignore click-and-release.
    Reset();
    fat::Properties disabled;
    disabled.enabled = false;
    Frame::inputs.push_back({3, 2, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({3, 2, MouseAction_RELEASE});
    CHECK_EQ(fat::Button("Off", disabled), false);
    CHECK_EQ(Nth(0).props.enabled, false);

    // Disabled checkbox does not toggle and keeps its checked glyph.
    Reset();
    bool checked = true;
    Frame::inputs.push_back({2, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({2, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Checkbox("opt", &checked, disabled), false);
    CHECK_EQ(checked, true);
    CHECK_EQ(Nth(0).str, "[x] opt");

    // Hidden widgets emit no output and ignore clicks.
    Reset();
    fat::Properties hidden;
    hidden.visible = false;
    Frame::inputs.push_back({2, 1, MouseAction_LEFTPRESS});
    Frame::inputs.push_back({2, 1, MouseAction_RELEASE});
    CHECK_EQ(fat::Text("secret", hidden), false);
    CHECK_EQ(Nth(0).str, "");

    // Different() detects property changes even when geometry matches.
    Frame::cur = {1, 1};
    TextWidget plain("hi");
    Frame::cur = {1, 1};
    TextWidget tagged("hi");
    tagged.props.number = 1;
    CHECK_EQ(plain.Different(&tagged), true);

    // Table accepts properties and applies SGR styling.
    Reset();
    fat::Properties tableProps;
    tableProps.dim = true;
    fat::Table({"A"}, {{"1"}}, tableProps);
    CHECK(Nth(0).str.find("\033[2m") == 0u);

    PopAllWindows();
  }

  void TestTextInput() {
    std::string buf = "ab";
    Frame::cur      = {2, 2};
    // Click inside field at end (col 5 -> after 'a', 'b').
    Frame::inputs   = {
      {5, 2, MouseAction_LEFTPRESS}
    };
    CHECK(!fat::TextInput(9'001, &buf, 12));
    CHECK(Frame::hasFocusedTextInput);
    CHECK_EQ(Frame::focusedTextInputID, 9'001u);

    // Type 'c' at end.
    Frame::inputs.clear();
    Frame::keyInputs = {
      {KeyAction_CHAR, 'c'}
    };
    Frame::cur = {2, 2};
    CHECK(fat::TextInput(9'001, &buf, 12));
    CHECK_EQ(buf, std::string("abc"));

    // Move left twice and insert 'X' -> "aXbc".
    Frame::keyInputs = {
      {KeyAction_LEFT, 0  },
      {KeyAction_LEFT, 0  },
      {KeyAction_CHAR, 'X'},
    };
    Frame::cur = {2, 2};
    CHECK(fat::TextInput(9'001, &buf, 12));
    CHECK_EQ(buf, std::string("aXbc"));

    // Backspace removes 'X' -> "abc", then Delete removes 'b' -> "ac".
    Frame::keyInputs = {
      {KeyAction_BACKSPACE, 0},
      {KeyAction_DELETE,    0},
    };
    Frame::cur = {2, 2};
    CHECK(fat::TextInput(9'001, &buf, 12));
    CHECK_EQ(buf, std::string("ac"));

    // Right arrow moves past 'c', Delete at end is a no-op, Backspace removes 'c'.
    Frame::keyInputs = {
      {KeyAction_RIGHT,     0},
      {KeyAction_DELETE,    0},
      {KeyAction_BACKSPACE, 0},
    };
    Frame::cur = {2, 2};
    CHECK(fat::TextInput(9'001, &buf, 12));
    CHECK_EQ(buf, std::string("a"));

    // Click outside unfocuses; subsequent typing does nothing.
    Frame::inputs = {
      {20, 20, MouseAction_LEFTPRESS}
    };
    Frame::keyInputs = {
      {KeyAction_CHAR, 'Z'}
    };
    Frame::cur = {2, 2};
    CHECK(!fat::TextInput(9'001, &buf, 12));
    CHECK(!Frame::hasFocusedTextInput);
    CHECK_EQ(buf, std::string("a"));
  }

  void TestWindowResize() {
    Frame::size     = {60, 30};
    Frame::lastSize = {60, 30};

    // Start window at (10, 5) with interior (10, 6) -> outer (12 x 8):
    // left=10, right=21, top=5, bottom=12.
    // Thirds of top border: width=12, 12/3=4 -> middle third is cols 14..17.
    PushRootWindow();
    Frame::cur = {10, 5};
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].pos.x, 10u);
    CHECK_EQ(Frame::windows[501].pos.y, 5u);
    CHECK_EQ(Frame::windows[501].size.w, 10u);
    CHECK_EQ(Frame::windows[501].size.h, 6u);

    // Drag middle third of top border (col 15, row 5) -> moves window, does not resize.
    Frame::inputs = {
      {15, 5, MouseAction_LEFTPRESS},
      {18, 7, MouseAction_LEFTDRAG },
      {18, 7, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].pos.x, 13u);
    CHECK_EQ(Frame::windows[501].pos.y, 7u);
    CHECK_EQ(Frame::windows[501].size.w, 10u);
    CHECK_EQ(Frame::windows[501].size.h, 6u);

    // Now outer rect is left=13, right=24, top=7, bottom=14.
    // Drag right border (col 24, row 10) right by 3 -> width becomes 13.
    Frame::inputs = {
      {24, 10, MouseAction_LEFTPRESS},
      {27, 10, MouseAction_LEFTDRAG },
      {27, 10, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].pos.x, 13u);
    CHECK_EQ(Frame::windows[501].size.w, 13u);
    CHECK_EQ(Frame::windows[501].size.h, 6u);

    // Drag left border (col 13, row 10) left by 2 -> x becomes 11, width becomes 15.
    Frame::inputs = {
      {13, 10, MouseAction_LEFTPRESS},
      {11, 10, MouseAction_LEFTDRAG },
      {11, 10, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].pos.x, 11u);
    CHECK_EQ(Frame::windows[501].size.w, 15u);

    // Drag bottom border (col 18, row 14) down by 2 -> height becomes 8.
    Frame::inputs = {
      {18, 14, MouseAction_LEFTPRESS},
      {18, 16, MouseAction_LEFTDRAG },
      {18, 16, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].size.h, 8u);

    // Drag top border left third (col 11, row 7) down by 1 -> y becomes 8, h becomes 7.
    // Outer right is 11 + 15 + 1 = 27, so col 11 is top-left corner (left+top resize).
    // Use col 13 (top edge left third, non-corner) for pure top resize.
    Frame::inputs = {
      {13, 7, MouseAction_LEFTPRESS},
      {13, 8, MouseAction_LEFTDRAG },
      {13, 8, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(501, "Resize", {10, 6}));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[501].pos.y, 8u);
    CHECK_EQ(Frame::windows[501].size.h, 7u);
    CHECK_EQ(Frame::windows[501].pos.x, 11u);
    CHECK_EQ(Frame::windows[501].size.w, 15u);
  }

  void TestWindowNoResize() {
    Frame::size     = {60, 30};
    Frame::lastSize = {60, 30};
    fat::Properties props;
    props.noResize = true;

    // Start window at (10, 5) with interior (10, 6) -> outer (12 x 8):
    // left=10, right=21, top=5, bottom=12.
    PushRootWindow();
    Frame::cur = {10, 5};
    CHECK(fat::BeginWindow(502, "Fixed", {10, 6}, props));
    fat::EndWindow();
    PopAllWindows();

    // Dragging right border does nothing.
    Frame::inputs = {
      {21, 8, MouseAction_LEFTPRESS},
      {26, 8, MouseAction_LEFTDRAG },
      {26, 8, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(502, "Fixed", {10, 6}, props));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[502].size.w, 10u);
    CHECK_EQ(Frame::windows[502].size.h, 6u);

    // Dragging left third of top border moves window instead of resizing.
    Frame::inputs = {
      {10, 5, MouseAction_LEFTPRESS},
      {12, 6, MouseAction_LEFTDRAG },
      {12, 6, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(502, "Fixed", {10, 6}, props));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[502].pos.x, 12u);
    CHECK_EQ(Frame::windows[502].pos.y, 6u);
    CHECK_EQ(Frame::windows[502].size.w, 10u);
    CHECK_EQ(Frame::windows[502].size.h, 6u);

    // Setting NoResize = "false" explicitly allows resizing.
    props.noResize = false;
    Frame::inputs  = {
      {23, 9, MouseAction_LEFTPRESS},
      {26, 9, MouseAction_LEFTDRAG },
      {26, 9, MouseAction_RELEASE  },
    };
    PushRootWindow();
    CHECK(fat::BeginWindow(502, "Fixed", {10, 6}, props));
    fat::EndWindow();
    PopAllWindows();
    CHECK_EQ(Frame::windows[502].size.w, 13u);
  }

  void TestDropdown() {
    int32_t                        selected = 0;
    const std::vector<std::string> opts     = {"Alpha", "Beta", "Gamma"};

    // Initial closed state.
    Frame::cur = {3, 4};
    CHECK(!fat::Dropdown(8'001, opts, &selected, 14));
    CHECK_EQ(Nth(0).a.h, 1u);
    CHECK_EQ(Nth(0).a.w, 14u);

    // Click header to open (1 empty cell padding on left, right, and bottom).
    Reset();
    Frame::cur    = {3, 4};
    Frame::inputs = {
      {5, 4, MouseAction_LEFTPRESS}
    };
    CHECK(!fat::Dropdown(8'001, opts, &selected, 14));
    CHECK_EQ(Nth(0).a.x, 2u);
    CHECK_EQ(Nth(0).a.y, 4u);
    CHECK_EQ(Nth(0).a.w, 16u);  // 14 + left/right padding
    CHECK_EQ(Nth(0).a.h, 5u);   // header + 3 options + bottom padding

    // Click second option ("Beta" at row 6) to select and close.
    Reset();
    Frame::cur    = {3, 4};
    Frame::inputs = {
      {5, 6, MouseAction_LEFTPRESS}
    };
    CHECK(fat::Dropdown(8'001, opts, &selected, 14));
    CHECK_EQ(selected, 1);
    CHECK_EQ(Nth(0).a.h, 1u);

    // Reopen, then click outside to close without changing selection.
    Reset();
    Frame::cur    = {3, 4};
    Frame::inputs = {
      {5, 4, MouseAction_LEFTPRESS}
    };
    CHECK(!fat::Dropdown(8'001, opts, &selected, 14));
    CHECK_EQ(Nth(0).a.h, 5u);

    Reset();
    Frame::cur    = {3, 4};
    Frame::inputs = {
      {40, 20, MouseAction_LEFTPRESS}
    };
    CHECK(!fat::Dropdown(8'001, opts, &selected, 14));
    CHECK_EQ(selected, 1);
    CHECK_EQ(Nth(0).a.h, 1u);
  }

  void TestScopedTable() {
    Frame::size     = {80, 30};
    Frame::lastSize = {80, 30};
    Frame::tables.clear();

    PushRootWindow();
    Frame::cur = {2, 2};

    fat::Properties row0Props;
    fat::Properties col0Props;
    fat::Properties col1Props;
    fat::Properties ignoredProps;
    row0Props.h    = 2;
    col0Props.w    = 6;
    col1Props.w    = 8;
    ignoredProps.w = 20;
    ignoredProps.h = 20;

    CHECK(fat::BeginTable(901, 2, 2));
    // Grid is not emitted during BeginTable().
    CHECK(Frame::widgets.empty());

    CHECK(fat::TableNextRow(row0Props));
    CHECK(fat::TableNextColumn(col0Props));
    // Cell (0,0): x=3, y=3, w=6, h=2.
    CHECK_EQ(Frame::cur.x, 3u);
    CHECK_EQ(Frame::cur.y, 3u);
    CHECK_EQ(Frame::clip.w, 6u);
    CHECK_EQ(Frame::clip.h, 2u);
    fat::Text("ABCDEFGHIJ");  // Clipped to 6 chars

    CHECK(fat::TableNextColumn(col1Props));
    // Cell (0,1): x=10, y=3, w=8, h=2.
    CHECK_EQ(Frame::cur.x, 10u);
    CHECK_EQ(Frame::cur.y, 3u);
    CHECK_EQ(Frame::clip.w, 8u);
    CHECK_EQ(Frame::clip.h, 2u);
    fat::Text("OK");

    // Row 1+ props must be ignored for global row/column settings.
    CHECK(fat::TableNextRow(ignoredProps));
    CHECK(fat::TableNextColumn(ignoredProps));
    CHECK_EQ(Frame::cur.x, 3u);
    CHECK_EQ(Frame::cur.y, 6u);
    CHECK_EQ(Frame::clip.w, 6u);
    CHECK_EQ(Frame::clip.h, 2u);
    fat::Text("R1C0");

    CHECK(fat::TableNextColumn(ignoredProps));
    CHECK_EQ(Frame::cur.x, 10u);
    CHECK_EQ(Frame::cur.y, 6u);
    CHECK_EQ(Frame::clip.w, 8u);
    CHECK_EQ(Frame::clip.h, 2u);
    bool flag = false;
    fat::Checkbox("C", &flag);

    fat::EndTable();
    PopAllWindows();

    // Outer size: w = 1 + (6+1) + (8+1) = 17, h = 1 + (2+1) + (2+1) = 7.
    CHECK_EQ(Frame::tables[901].totalW, 17u);
    CHECK_EQ(Frame::tables[901].totalH, 7u);
    CHECK_EQ(Frame::tables[901].colWidths[0], 6u);
    CHECK_EQ(Frame::tables[901].colWidths[1], 8u);
    CHECK_EQ(Frame::tables[901].rowHeights[0], 2u);
    CHECK_EQ(Frame::tables[901].rowHeights[1], 2u);

    // Grid widget must be emitted in EndTable() with an iid strictly behind all cells.
    CHECK_EQ(Frame::widgets.size(), 5u);
    const auto first = Frame::widgets.begin();
    CHECK_EQ(first->second->a.x, 2u);
    CHECK_EQ(first->second->a.y, 2u);
    CHECK_EQ(first->second->a.w, 17u);
    CHECK_EQ(first->second->a.h, 7u);

    // First cell text must be clipped to width 6.
    auto it = first;
    ++it;
    CHECK_EQ(it->second->a.w, 6u);
    CHECK_EQ(it->second->str, "ABCDEF");

    // Properties w, h, x, y fields exist and participate in equality.
    fat::Properties pA;
    fat::Properties pB;
    pA.w = 10;
    pA.h = 4;
    pA.x = 2;
    pA.y = 3;
    pB   = pA;
    CHECK(pA == pB);
    pB.x = 5;
    CHECK(pA != pB);

    // TableNextRow(int32_t height) sets per-row fixed heights.
    Reset();
    PushRootWindow();
    Frame::cur = {1, 1};
    CHECK(fat::BeginTable(903, 2, 2));
    CHECK(fat::TableNextRow(3));
    CHECK(fat::TableNextColumn(col0Props));
    CHECK_EQ(Frame::clip.h, 3u);
    CHECK(fat::TableNextRow(1));
    CHECK(fat::TableNextColumn());
    CHECK_EQ(Frame::cur.y, 6u);
    CHECK_EQ(Frame::clip.h, 1u);
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[903].rowHeights[0], 3u);
    CHECK_EQ(Frame::tables[903].rowHeights[1], 1u);
    CHECK_EQ(Frame::tables[903].totalH, 7u);
  }

  void TestScopedTableResize() {
    Frame::size     = {80, 30};
    Frame::lastSize = {80, 30};
    Frame::tables.clear();

    fat::Properties rowProps;
    fat::Properties col0Props;
    fat::Properties col1Props;
    rowProps.h  = 2;
    col0Props.w = 6;
    col1Props.w = 8;

    // Frame 1: table at (2, 2), cols {6, 8}, rows {2, 2}.
    // vDivX = {9, 18}, hDivY = {5, 8}.
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::TableNextRow();
    fat::TableNextColumn();
    fat::TableNextColumn();
    fat::EndTable();
    PopAllWindows();

    // Corner intersection (9, 5) must NOT resize either axis.
    Frame::inputs = {
      {9,  5, MouseAction_LEFTPRESS},
      {12, 7, MouseAction_LEFTDRAG },
      {12, 7, MouseAction_RELEASE  },
    };
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::TableNextRow();
    fat::TableNextColumn();
    fat::TableNextColumn();
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[902].colWidths[0], 6u);
    CHECK_EQ(Frame::tables[902].rowHeights[0], 2u);

    // Drag vertical divider (9, 3) right by 3 -> col 0 becomes 9, row height unchanged.
    Frame::inputs = {
      {9,  3, MouseAction_LEFTPRESS},
      {12, 6, MouseAction_LEFTDRAG },
      {12, 6, MouseAction_RELEASE  },
    };
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::TableNextRow();
    fat::TableNextColumn();
    fat::TableNextColumn();
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[902].colWidths[0], 9u);
    CHECK_EQ(Frame::tables[902].rowHeights[0], 2u);

    // Drag horizontal divider (5, 5) down by 2 -> row 0 becomes 4, col 0 stays 9.
    Frame::inputs = {
      {5, 5, MouseAction_LEFTPRESS},
      {8, 7, MouseAction_LEFTDRAG },
      {8, 7, MouseAction_RELEASE  },
    };
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::TableNextRow();
    fat::TableNextColumn();
    fat::TableNextColumn();
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[902].colWidths[0], 9u);
    CHECK_EQ(Frame::tables[902].rowHeights[0], 4u);

    // Persistence: next frame still overrides initial props.w/h.
    Frame::inputs.clear();
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[902].colWidths[0], 9u);
    CHECK_EQ(Frame::tables[902].rowHeights[0], 4u);

    // Locked table (noResize) ignores divider drags.
    fat::Properties lockedProps;
    lockedProps.noResize = true;
    Frame::inputs        = {
      {12, 3, MouseAction_LEFTPRESS},
      {16, 3, MouseAction_LEFTDRAG },
      {16, 3, MouseAction_RELEASE  },
    };
    PushRootWindow();
    Frame::cur = {2, 2};
    CHECK(fat::BeginTable(902, 2, 2, lockedProps));
    fat::TableNextRow(rowProps);
    fat::TableNextColumn(col0Props);
    fat::TableNextColumn(col1Props);
    fat::EndTable();
    PopAllWindows();
    CHECK_EQ(Frame::tables[902].colWidths[0], 9u);
  }

  void TestWindowInfo() {
    Frame::size     = {60, 20};
    Frame::lastSize = {60, 20};
    Frame::windows.clear();

    PushRootWindow();
    fat::SetWindowScroll(2, 5);
    const fat::WindowInfo info = fat::GetWindowInfo();
    CHECK_EQ(info.size.w, 60u);
    CHECK_EQ(info.size.h, 20u);
    CHECK_EQ(info.scrollX, 2);
    CHECK_EQ(info.scrollY, 5);

    // Pinning a footer to SIZE.h + scrollY renders at screen row SIZE.h.
    fat::SetCursor({1, 20u + static_cast<uint32_t>(info.scrollY)});
    fat::Text("footer");
    CHECK_EQ(Frame::widgets.size(), 1u);
    CHECK_EQ(Frame::widgets.begin()->second->a.y, 20u);

    // Negative scroll values clamp to 0.
    fat::SetWindowScroll(-3, -4);
    const fat::WindowInfo clamped = fat::GetWindowInfo();
    CHECK_EQ(clamped.scrollX, 0);
    CHECK_EQ(clamped.scrollY, 0);
    PopAllWindows();
  }

  void Run(const char* name, void (*fn)()) {
    const auto before = failures;

    Reset();
    fn();

    std::printf("%-24s %s\n", name, failures == before ? "ok" : "FAILED");
  }
}  // namespace

int main() {
  Run("Text", TestText);
  Run("Text click", TestTextClick);
  Run("Rect", TestRect);
  Run("Rect click", TestRectClick);
  Run("Button", TestButton);
  Run("Button click", TestButtonClick);
  Run("Checkbox", TestCheckbox);
  Run("Checkbox click", TestCheckboxClick);
  Run("SameLine", TestSameLine);
  Run("SameLine Unicode", TestSameLineUnicode);
  Run("Different", TestDifferent);
  Run("Frame diff", TestFrameDiff);
  Run("Escape helpers", TestEscapeHelpers);
  Run("StringSizes", TestStringSizes);
  Run("Frame api", TestFrameApi);
  Run("Elapsed", TestElapsed);
  Run("Stop flag", TestStopFlag);
  Run("Root window", TestRootWindow);
  Run("Root scroll", TestRootScroll);
  Run("Window scroll", TestWindowScroll);
  Run("Window scrollbar", TestWindowScrollbar);
  Run("Partial clipping", TestPartialClipping);
  Run("Table", TestTable);
  Run("Widget properties", TestWidgetProperties);
  Run("TextInput", TestTextInput);
  Run("Window resize", TestWindowResize);
  Run("Window NoResize", TestWindowNoResize);
  Run("Dropdown", TestDropdown);
  Run("Scoped table", TestScopedTable);
  Run("Scoped tbl resize", TestScopedTableResize);
  Run("Window info", TestWindowInfo);

  std::printf("\n%d checks, %d failure(s)\n", checks, failures);

  return failures == 0 ? 0 : 1;
}
