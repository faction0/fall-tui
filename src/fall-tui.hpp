#ifndef FALL_TUI_HPP
#define FALL_TUI_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fat {
  struct Size {
    uint32_t w = 0;
    uint32_t h = 0;

    bool operator==(const Size &o) const {
      return w == o.w && h == o.h;
    }

    bool operator!=(const Size &o) const {
      return w != o.w || h != o.h;
    }
  };

  struct Position {
    uint32_t x = 0;
    uint32_t y = 0;
  };

  struct Area : Size, Position {};

  struct Color {
    int16_t r = -1;  // 0..255, -1 for default
    int16_t g = -1;
    int16_t b = -1;

    bool IsSet() const {
      return r >= 0 && r <= 255 && g >= 0 && g <= 255 && b >= 0 && b <= 255;
    }

    bool operator==(const Color &o) const {
      return r == o.r && g == o.g && b == o.b;
    }

    bool operator!=(const Color &o) const {
      return !(*this == o);
    }
  };

  struct Properties {
    uint32_t id = 0;

    bool enabled = true;
    bool visible = true;

    bool bold      = false;
    bool dim       = false;
    bool italic    = false;
    bool underline = false;

    Color fgColor = {};
    Color bgColor = {};

    uint32_t w = 0;
    uint32_t h = 0;
    uint32_t x = 0;
    uint32_t y = 0;

    int32_t number = 0;

    bool noResize = false;

    bool operator==(const Properties &o) const {
      return id == o.id && enabled == o.enabled && visible == o.visible && bold == o.bold && dim == o.dim &&
             italic == o.italic && noResize == o.noResize && underline == o.underline &&
             fgColor == o.fgColor && bgColor == o.bgColor && number == o.number && w == o.w && h == o.h &&
             x == o.x && y == o.y;
    }

    bool operator!=(const Properties &o) const {
      return !(*this == o);
    }
  };

  typedef Position Cursor;

  void Start();
  void Stop();

  void Begin();
  void End();

  bool Text(std::string s, const Properties &props = {});
  bool Button(std::string s, const Properties &props = {});
  bool Rect(fat::Size size, const Properties &props = {});

  // A horizontal interactive slider bound to value, clamped to [min, max].
  // width is the total width in cells. Returns true when value changes.
  bool Slider(uint32_t          id,
              int32_t*          value,
              int32_t           min,
              int32_t           max,
              uint32_t          width = 20,
              const Properties &props = {});

  // A toggleable checkbox bound to checked. Returns true on the frame it is toggled.
  bool Checkbox(std::string label, bool* checked, const Properties &props = {});

  // A single-line interactive text input field bound to text.
  // Supports regular printable keys, arrow movement, backspace, and delete.
  // Returns true when text changes.
  bool TextInput(uint32_t id, std::string* text, uint32_t width = 20, const Properties &props = {});

  // A dropdown selector bound to selectedIndex choosing from options.
  // Returns true on the frame selectedIndex changes.
  bool Dropdown(uint32_t                        id,
                const std::vector<std::string> &options,
                int32_t*                        selectedIndex,
                uint32_t                        width = 0,
                const Properties               &props = {});

  // A bordered table with optional column headers and body rows.
  // Returns true on the frame it is clicked and released on.
  bool Table(const std::vector<std::string>              &headers,
             const std::vector<std::vector<std::string>> &rows,
             const Properties                            &props = {});

  // A scoped container table whose cells can hold interactive widgets.
  // Row 0's TableNextRow(props) and every TableNextColumn(props) in row 0
  // configure initial row height (props.h) / column widths (props.w) and resize
  // locks (props.noResize). The grid is emitted in EndTable() behind its cells.
  bool BeginTable(uint32_t id, uint32_t cols, uint32_t rows, const Properties &props = {});
  bool TableNextRow(const Properties &props = {});
  bool TableNextRow(int32_t height);
  bool TableNextColumn(const Properties &props = {});
  void EndTable();

  // A movable, resizable window with a centred title. `size` is the initial
  // interior size; the border adds one cell on every side. Widgets created
  // between BeginWindow() and EndWindow() are laid out from the window's top
  // left corner and clipped to its interior.

  // Dragging the middle third of the top border moves it; dragging any other
  // border cell resizes it unless props.noResize is enabled
  // (windows are resizable by default). When NoResize is enabled, dragging
  // anywhere on the top border moves the window. Returns false when the
  // window cannot fit in the frame; EndWindow() then does nothing.
  bool BeginWindow(uint32_t id, std::string title, Size size, const Properties &props = {});

  // Mark current's window end
  void EndWindow();

  uint32_t ElapsedSinceBegin(bool micro = false);

  Position GetCursor();

  struct WindowInfo {
    Position pos;
    Size     size;
    int32_t  scrollX  = 0;
    int32_t  scrollY  = 0;
    uint32_t contentW = 0;
    uint32_t contentH = 0;
  };

  Size       GetFrameSize();
  WindowInfo GetWindowInfo();
  WindowInfo GetWindowInfo(uint32_t id);
  void       SetWindowScroll(int32_t scrollX, int32_t scrollY);

  void SetCursor(Position c);

  bool StopRequested();
  void RequestStop();

  // Places the next widget immediately to the right of the previous one,
  // on the same line. Widgets created afterwards go back to the regular
  // cursor, below the same-line chain.
  void SameLine();

  // Runs callback every intervalMs milliseconds on a background thread until
  // Stop() is called or fat::Stop()/RequestStop() is triggered.
  // Of course ideally to be used for animations, but you can use it for whatever.
  class AnimationThread {
  public:
    AnimationThread() = default;
    AnimationThread(uint32_t intervalMs, std::function<void()> callback);
    ~AnimationThread();

    AnimationThread(const AnimationThread &)            = delete;
    AnimationThread &operator=(const AnimationThread &) = delete;
    AnimationThread(AnimationThread &&)                 = delete;
    AnimationThread &operator=(AnimationThread &&)      = delete;

    void Start(uint32_t intervalMs, std::function<void()> callback);
    void Stop();
    bool IsRunning() const;

  private:
    std::atomic<bool>       running {false};
    std::mutex              mtx;
    std::condition_variable cv;
    std::thread             worker;
  };
}  // namespace fat

#endif