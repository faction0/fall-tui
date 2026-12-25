// Demo application for fall-tui.
//
// It walks through the whole public API:
//
//   Start/Stop, Begin/End          - application and frame lifecycle
//   Text, Button, Rect             - the widgets
//   SameLine                       - horizontal layout
//   GetCursor, SetCursor           - manual cursor placement
//   GetFrameSize                   - reacting to the terminal size
//   ElapsedSinceBegin              - frame build time
//   StopRequested, RequestStop     - shutting down from a widget
//
// Mouse only: clicking a tab switches page, clicking a widget updates counters.

#include "src/fall-tui.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace {
  enum Page : uint8_t {
    Page_Overview  = 0,
    Page_Widgets   = 1,
    Page_Layout    = 2,
    Page_Windows   = 3,
    Page_Colors    = 4,
    Page_Animation = 5,
    Page_Quit      = 6,
    Page_Count     = 7
  };

  constexpr std::array<const char*, Page_Count> TITLES =
    {"overview", "widgets", "layout", "windows", "colors", "animation", "quit"};

  // The active tab has no styling to lean on, so it is drawn in caps.
  constexpr std::array<const char*, Page_Count> TITLES_ACTIVE =
    {"OVERVIEW", "WIDGETS", "LAYOUT", "WINDOWS", "COLORS", "ANIMATION", "QUIT"};

  // ~60 fps. Only widgets that changed are repainted, so ticking this often is
  // cheap even though Begin()/End() run every time.
  constexpr auto TICK = std::chrono::milliseconds(16);

  // Smallest terminal the layout below fits in.
  constexpr uint32_t MIN_TERM_W = 60;
  constexpr uint32_t MIN_TERM_H = 26;

  struct Demo {
    bool useBack       = true;
    bool useFore       = true;
    bool animRunning   = false;
    bool checkboxValue = false;

    uint8_t page = Page_Overview;

    int32_t bgB = 96;
    int32_t bgG = 48;
    int32_t bgR = 24;
    int32_t fgB = 120;
    int32_t fgG = 220;
    int32_t fgR = 255;

    int32_t counter        = 0;
    int32_t sliderValue    = 50;
    int32_t dropdownIndex  = 0;
    int32_t animIntervalMs = 80;

    uint32_t textClicks   = 0;
    uint32_t buttonClicks = 0;

    std::atomic<int32_t> animDir {1};
    std::atomic<int32_t> animPos {0};
    std::atomic<int32_t> animTick {0};

    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();

    std::string textInputValue = "hello";

    fat::AnimationThread animThread;
  };

  uint32_t Uptime(const Demo &d) {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - d.started)
      .count();
  }

  // Text() already advanced the cursor, so moving down one more row leaves an
  // empty line.
  void BlankLine() {
    const auto c = fat::GetCursor();
    fat::SetCursor({c.x, c.y + 1});
  }

  // Tab bar built entirely with SameLine(); returns the clicked tab or -1.
  int8_t TabBar(const uint8_t active) {
    int8_t clicked = -1;

    for (uint8_t i = 0; i < Page_Count; i++) {
      if (i > 0)
        fat::SameLine();

      const char* title = i == active ? TITLES_ACTIVE.at(i) : TITLES.at(i);

      if (fat::Button(title))
        clicked = i;
    }

    return clicked;
  }

  // A box with live numbers inside it. Rect() leaves the cursor below the box, so
  // the cursor is parked inside to write, then put back where the box ended.
  void StatPanel(const Demo &d) {
    const auto pos  = fat::GetCursor();
    const auto size = fat::GetFrameSize();

    fat::Rect({38, 3});

    fat::SetCursor({pos.x + 2, pos.y + 1});
    fat::Text("screen      : " + std::to_string(size.w) + " x " + std::to_string(size.h));
    fat::Text("frame build : " + std::to_string(fat::ElapsedSinceBegin(true)) + " us");
    fat::Text("uptime      : " + std::to_string(Uptime(d)) + " s");

    fat::SetCursor({pos.x, pos.y + 5});
  }

  void Overview(const Demo &d) {
    fat::Text("fall-tui - an immediate-mode terminal UI library.");
    BlankLine();

    StatPanel(d);
    BlankLine();
  }

  void Widgets(Demo &d) {
    fat::Text("Text() draws one row and moves the cursor down.");
    fat::Text("Button() returns true on the frame it is clicked.");
    BlankLine();

    if (fat::Button("dec")) {
      d.counter--;
      d.buttonClicks++;
    }

    fat::SameLine();
    if (fat::Button("reset")) {
      d.counter = 0;
      d.buttonClicks++;
    }

    fat::SameLine();
    if (fat::Button("inc")) {
      d.counter++;
      d.buttonClicks++;
    }

    fat::Text("counter = " + std::to_string(d.counter));
    BlankLine();

    fat::Text("Text() reports clicks as well:");
    if (fat::Text("  click this line"))
      d.textClicks++;

    fat::Text("button clicks = " + std::to_string(d.buttonClicks) +
              ", text clicks = " + std::to_string(d.textClicks));

    BlankLine();
    fat::Text("Slider() lets you click or drag to pick a value:");
    fat::Slider(1, &d.sliderValue, 0, 100, 24);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.sliderValue));

    BlankLine();
    fat::Checkbox("Enable option", &d.checkboxValue);
    fat::SameLine();
    fat::Text(d.checkboxValue ? "  (on)" : "  (off)");

    BlankLine();
    fat::Text("TextInput() supports typing, arrows, backspace, delete:");
    fat::TextInput(1, &d.textInputValue, 24);
    fat::SameLine();
    fat::Text(" \"" + d.textInputValue + "\"");

    BlankLine();
    fat::Text("Dropdown() selects one option from a list:");
    const std::vector<std::string> COLORS = {"Red", "Green", "Blue", "Yellow"};
    fat::Dropdown(1, COLORS, &d.dropdownIndex, 16);

    BlankLine();
    fat::Text("Table() renders headers, rows, and aligned borders:");
    fat::Table(
      {
        "Widget",
        "Value",
        "Clicks"
    },
      {
        {"Counter", std::to_string(d.counter), std::to_string(d.buttonClicks)},
        {"Slider", std::to_string(d.sliderValue), "-"},
        {"Checkbox", d.checkboxValue ? "on" : "off", "-"},
        {"Text", "clickable", std::to_string(d.textClicks)},
      });

    BlankLine();
    fat::Text("BeginTable() holds interactive widgets (drag dividers to resize):");
    if (fat::BeginTable(1, 4, 2)) {
      fat::Properties rowProps, col0Props, col1Props, col2Props, col3Props;
      col0Props.w = 12;
      col1Props.w = 18;
      col2Props.w = 18;

      col3Props.w        = 20;
      col3Props.noResize = true;

      if (fat::TableNextRow(3)) {
        if (fat::TableNextColumn(col0Props))
          if (fat::Button("inc")) {
            d.counter++;
            d.buttonClicks++;
          }
        if (fat::TableNextColumn(col1Props))
          fat::Checkbox("Enable", &d.checkboxValue);
        if (fat::TableNextColumn(col2Props))
          fat::Slider(2, &d.sliderValue, 0, 100, 16);

        if (fat::TableNextColumn(col3Props))
          fat::Text("NoResize column");
      }

      if (fat::TableNextRow(1)) {
        if (fat::TableNextColumn())
          fat::Text("n=" + std::to_string(d.counter));
        if (fat::TableNextColumn())
          fat::TextInput(2, &d.textInputValue, 16);
        if (fat::TableNextColumn())
          fat::Dropdown(2, COLORS, &d.dropdownIndex, 14);
      }

      fat::EndTable();
    }
    BlankLine();  // because of overlay
  }

  void Layout() {
    fat::Text("SameLine() puts the next widget right after the last one.");
    BlankLine();

    // SameLine() leaves no gap, so the spacing is part of the strings.
    fat::Text("alpha ");
    fat::SameLine();
    fat::Text("beta ");
    fat::SameLine();
    fat::Text("gamma");
    fat::Text("<- after the chain the cursor is back on the left column");

    BlankLine();
    fat::Text("Different sizes, one row, no overlap:");
    fat::Rect({8, 1});
    fat::SameLine();
    fat::Rect({12, 2});
    fat::SameLine();
    fat::Rect({6, 1});
    fat::Text("<- the row below starts under the tallest box");

    BlankLine();
    fat::Text("Unicode edge cases (| lands right after each string):");

    fat::Text("\xE6\xBC\xA2\xE5\xAD\x97");
    fat::SameLine();
    fat::Text("|  CJK wide: 4 cells (charwidth 2 each)");

    fat::Text("e\xCC\x81");
    fat::SameLine();
    fat::Text("|     NFD combining mark: 1 cell (single cluster)");

    fat::Text("a\xE2\x80\x8B"
              "b");
    fat::SameLine();
    fat::Text("|    zero-width space: 2 cells (U+200B is width 0)");

    fat::Text("\xE2\x9D\xA4\xEF\xB8\x8F");
    fat::SameLine();
    fat::Text("|    VS16 emoji: 2 cells (U+FE0F promotes width)");

    fat::Text("\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x92\xBB");
    fat::SameLine();
    fat::Text("|    ZWJ sequence: 2 cells (one cluster, base width)");

    fat::Text("\xF0\x9F\x87\xA8\xF0\x9F\x87\xB1");
    fat::SameLine();
    fat::Text("|    flag pair: 2 cells (regional indicator pair)");
  }

  void Windows() {
    if (fat::BeginWindow(1, "Resizable Window", {40, 10})) {
      fat::Text("Drag middle third of top border to move.");
      fat::Text("Drag any other border to resize.");
      fat::Button("Click me");
      fat::EndWindow();
    }

    fat::Properties fixedProps;
    fixedProps.noResize = true;
    if (fat::BeginWindow(3, "Fixed Window", {30, 5}, fixedProps)) {
      fat::Text("NoResize is enabled.");
      fat::EndWindow();
    }

    if (fat::BeginWindow(2, "Scrollable Window", {50, 12})) {
      fat::Text("Scroll down with the mouse wheel:");
      fat::Button("Top button");

      for (uint8_t i = 1; i <= 20; i++) fat::Text("Scrollable line " + std::to_string(i));

      fat::Button("Bottom button");
      fat::EndWindow();
    }
  }

  void Colors(Demo &d) {
    fat::Text("24-bit RGB colors via Properties::fgColor and Properties::bgColor.");
    BlankLine();

    fat::Checkbox("Enable fg", &d.useFore);
    fat::SameLine();
    fat::Text("  ");
    fat::SameLine();
    fat::Checkbox("Enable bg", &d.useBack);

    fat::SameLine();
    fat::Text("   ");
    fat::SameLine();
    if (fat::Button("Sunset")) {
      d.useBack = true;
      d.useFore = true;

      d.bgR = 140;
      d.bgG = 40;
      d.bgB = 60;

      d.fgR = 255;
      d.fgG = 240;
      d.fgB = 200;
    }

    fat::SameLine();
    if (fat::Button("Ocean")) {
      d.useBack = true;
      d.useFore = true;

      d.bgR = 16;
      d.bgG = 52;
      d.bgB = 96;

      d.fgR = 180;
      d.fgG = 240;
      d.fgB = 255;
    }

    fat::SameLine();
    if (fat::Button("Reset")) {
      d.useBack = false;
      d.useFore = false;
    }

    BlankLine();
    fat::Text("FG R ");
    fat::SameLine();
    fat::Slider(10, &d.fgR, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.fgR) + "   BG R ");
    fat::SameLine();
    fat::Slider(13, &d.bgR, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.bgR));

    fat::Text("FG G ");
    fat::SameLine();
    fat::Slider(11, &d.fgG, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.fgG) + "   BG G ");
    fat::SameLine();
    fat::Slider(14, &d.bgG, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.bgG));

    fat::Text("FG B ");
    fat::SameLine();
    fat::Slider(12, &d.fgB, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.fgB) + "   BG B ");
    fat::SameLine();
    fat::Slider(15, &d.bgB, 0, 255, 18);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.bgB));

    fat::Properties colorProps;
    colorProps.fgColor =
      d.useFore ? fat::Color {int16_t(d.fgR), int16_t(d.fgG), int16_t(d.fgB)} : fat::Color {};
    colorProps.bgColor =
      d.useBack ? fat::Color {int16_t(d.bgR), int16_t(d.bgG), int16_t(d.bgB)} : fat::Color {};

    BlankLine();
    fat::Text("Preview across widgets:", colorProps);
    fat::Button("Styled Button", colorProps);
    fat::SameLine();
    fat::Text("  ");
    fat::SameLine();
    fat::Checkbox("Styled Check", &d.checkboxValue, colorProps);
    fat::Rect({22, 1}, colorProps);
    fat::TextInput(3, &d.textInputValue, 22, colorProps);
    fat::SameLine();
    fat::Text("  ");
    fat::SameLine();
    fat::Dropdown(3, {"Red", "Green", "Blue"}, &d.dropdownIndex, 14, colorProps);
    fat::Table(
      {
        "Channel",
        "FG",
        "BG"
    },
      {
        {"R", d.useFore ? std::to_string(d.fgR) : "-", d.useBack ? std::to_string(d.bgR) : "-"},
        {"G", d.useFore ? std::to_string(d.fgG) : "-", d.useBack ? std::to_string(d.bgG) : "-"},
        {"B", d.useFore ? std::to_string(d.fgB) : "-", d.useBack ? std::to_string(d.bgB) : "-"},
      },
      colorProps);

    BlankLine();
    fat::Text("RGB gradient:");
    for (uint8_t i = 0; i < 24; i++) {
      if (i > 0)
        fat::SameLine();

      fat::Properties p;
      p.bgColor = {int16_t(i * 11), int16_t(255 - i * 10), int16_t(120 + (i % 12) * 11)};
      fat::Text("  ", p);
    }
  }

  void StartDemoAnimation(Demo &d) {
    d.animThread.Start(static_cast<uint32_t>(d.animIntervalMs), [&d]() {
      d.animTick.fetch_add(1);
      int32_t pos = d.animPos.load();
      int32_t dir = d.animDir.load();
      pos += dir;
      if (pos >= 23) {
        pos = 23;
        dir = -1;
      }
      if (pos <= 0) {
        pos = 0;
        dir = 1;
      }
      d.animPos.store(pos);
      d.animDir.store(dir);
    });
    d.animRunning = d.animThread.IsRunning();
  }

  void Animation(Demo &d) {
    fat::Text("AnimationThread invokes a callback every specified interval (ms).");
    BlankLine();

    if (fat::Button(d.animRunning ? "Stop" : "Start")) {
      if (d.animRunning) {
        d.animThread.Stop();
        d.animRunning = false;
      } else
        StartDemoAnimation(d);
    }

    fat::SameLine();
    fat::Text("  ");
    fat::SameLine();
    if (fat::Button("Reset")) {
      d.animTick.store(0);
      d.animPos.store(0);
      d.animDir.store(1);
    }

    BlankLine();
    fat::Text("Interval (ms): ");
    fat::SameLine();
    if (fat::Slider(20, &d.animIntervalMs, 20, 300, 24) && d.animRunning)
      StartDemoAnimation(d);
    fat::SameLine();
    fat::Text(" " + std::to_string(d.animIntervalMs) + " ms");

    const int32_t tick = d.animTick.load();
    const int32_t pos  = d.animPos.load();

    static constexpr std::array<const char*, 4> SPIN = {"|", "/", "-", "\\"};

    BlankLine();
    fat::Text(std::string("Status: ") + (d.animRunning ? "running " : "stopped ") + SPIN.at(tick % 4) +
              "   ticks = " + std::to_string(tick));

    BlankLine();
    fat::Text("Bouncing RGB scanner:");
    for (uint8_t i = 0; i < 24; i++) {
      if (i > 0)
        fat::SameLine();

      const int32_t   DIST = i > pos ? i - pos : pos - i;
      fat::Properties p;
      p.bgColor = DIST == 0   ? fat::Color {255, 240, 120}
                  : DIST == 1 ? fat::Color {220, 120, 60}
                  : DIST == 2 ? fat::Color {110, 45, 55}
                              : fat::Color {22, 26, 36};
      fat::Text("  ", p);
    }

    BlankLine();
    fat::Text("Color cycle:");
    for (uint8_t i = 0; i < 24; i++) {
      if (i > 0)
        fat::SameLine();

      const int32_t   PHASE = (i + tick) % 24;
      fat::Properties p;
      p.bgColor = {int16_t(PHASE * 11), int16_t(255 - PHASE * 10), int16_t(120 + (PHASE % 12) * 11)};
      fat::Text("  ", p);
    }
  }

  void Footer(const Demo &d) {
    const auto size = fat::GetFrameSize();
    const auto win  = fat::GetWindowInfo();

    const uint32_t scrollY = win.scrollY > 0 ? static_cast<uint32_t>(win.scrollY) : 0;
    const uint32_t footerY = size.h + scrollY;

    fat::SetCursor({1, footerY});
    fat::Text("clicks " + std::to_string(d.buttonClicks + d.textClicks) + "  counter " +
              std::to_string(d.counter));

    const std::string right = "frame " + std::to_string(fat::ElapsedSinceBegin(true)) + " us";
    const auto        w     = static_cast<uint32_t>(right.size());

    // Right-aligned, leaving room for the root scrollbar on the last column.
    if (w + 24 < size.w) {
      fat::SetCursor({size.w - w, footerY});
      fat::Text(right);
    }
  }

  void TooSmall() {
    fat::Text("terminal too small");
    BlankLine();
    fat::Text("this demo needs at least " + std::to_string(MIN_TERM_W) + " x " + std::to_string(MIN_TERM_H) +
              " cells");
    fat::Text("resize the window to continue");
  }
}  // namespace

int main() {
  fat::Start();

  Demo demo;

  while (!fat::StopRequested()) {
    fat::Begin();

    const auto size = fat::GetFrameSize();

    if (size.w < MIN_TERM_W || size.h < MIN_TERM_H) {
      TooSmall();
    } else {
      const int8_t tab = TabBar(demo.page);

      if (tab == Page_Quit)
        fat::RequestStop();
      else if (tab >= 0 && tab != demo.page) {
        demo.page = tab;
        fat::SetWindowScroll(0, 0);
      }

      BlankLine();

      switch (demo.page) {
        case Page_Overview : Overview(demo); break;
        case Page_Widgets  : Widgets(demo); break;
        case Page_Layout   : Layout(); break;
        case Page_Windows  : Windows(); break;

        case Page_Colors    : Colors(demo); break;
        case Page_Animation : Animation(demo); break;

        default : break;
      }

      Footer(demo);
    }

    fat::End();

    if (!fat::StopRequested())
      std::this_thread::sleep_for(TICK);
  }

  demo.animThread.Stop();
  fat::Stop();
}
