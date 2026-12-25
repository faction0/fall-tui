#ifndef FALL_TUI_WIDGETS_HPP
#define FALL_TUI_WIDGETS_HPP

#include "../fall-tui-context.hpp"
#include <cmath>
#include <cstdint>
#include <string>

// One widget per translation unit (all in src/widgets/):
//   widget-base.cpp      -> WidgetBase
//   widget-text.cpp      -> TextWidget
//   widget-rect.cpp      -> RectWidget
//   widget-window.cpp    -> WindowWidget
//   widget-button.cpp    -> ButtonWidget
//   widget-slider.cpp    -> SliderWidget
//   widget-checkbox.cpp  -> CheckboxWidget
//   widget-table.cpp     -> TableWidget
//   widget-textinput.cpp -> TextInputWidget
//   widget-dropdown.cpp  -> DropdownWidget

struct WidgetBase {
  bool overlay = false;

  uint32_t iid = 0;
  uint32_t uid = 0;

  fat::Area       a;
  std::string     str;
  fat::Properties props;

  bool Clicked() const;

  virtual bool Different(const WidgetBase* o) const;
  virtual ~WidgetBase() = default;

  bool Append(std::string &s, const std::string &c);
};

struct TextWidget : WidgetBase {
  bool Different(const WidgetBase* o) const override;
  TextWidget(std::string s);
};

struct RectWidget : WidgetBase {
  RectWidget(const uint32_t id, fat::Size size);
  RectWidget(fat::Size size);
};

struct WindowWidget : WidgetBase {
  bool Different(const WidgetBase* o) const override;
  WindowWidget(uint32_t      id,
               std::string   title,
               fat::Size     size,
               fat::Position pos,
               uint32_t      contentH = 0,
               int32_t       scrollY  = 0);
};

struct ButtonWidget : WidgetBase {
  bool Different(const WidgetBase* o) const override;
  ButtonWidget(std::string s);
};

struct SliderWidget : WidgetBase {
  bool changed = false;

  bool Different(const WidgetBase* o) const override;
  SliderWidget(uint32_t               id,
               int32_t*               var,
               int32_t                min,
               int32_t                max,
               uint32_t               width,
               const fat::Properties &props = {});
};

struct CheckboxWidget : WidgetBase {
  bool toggled = false;

  bool Different(const WidgetBase* o) const override;
  CheckboxWidget(std::string label, bool* checked, const fat::Properties &props = {});
};

struct TextInputWidget : WidgetBase {
  bool changed = false;

  bool Different(const WidgetBase* o) const override;
  TextInputWidget(uint32_t id, std::string* text, uint32_t width, const fat::Properties &props = {});
};

struct DropdownWidget : WidgetBase {
  bool changed = false;

  bool Different(const WidgetBase* o) const override;
  DropdownWidget(uint32_t                        id,
                 const std::vector<std::string> &options,
                 int32_t*                        selectedIndex,
                 uint32_t                        width,
                 const fat::Properties          &props = {});
};

uint32_t DropdownWidth(const std::vector<std::string> &options, uint32_t requestedWidth);

struct TableWidget : WidgetBase {
  bool Different(const WidgetBase* o) const override;
  TableWidget(const std::vector<std::string> &headers, const std::vector<std::vector<std::string>> &rows);
  TableWidget(const std::vector<uint32_t> &colWidths,
              const std::vector<uint32_t> &rowHeights,
              fat::Position                origin);
};

std::vector<uint32_t> TableColumnWidths(const std::vector<std::string>              &headers,
                                        const std::vector<std::vector<std::string>> &rows);

uint32_t TableTotalWidth(const std::vector<uint32_t> &colWidths);
uint32_t TableTotalHeight(bool hasHeaders, size_t rowCount);
uint32_t TableGridWidth(const std::vector<uint32_t> &colWidths);
uint32_t TableGridHeight(const std::vector<uint32_t> &rowHeights);

bool     IsWidgetInputAllowed(uint32_t iid, const mouseInput &input);
uint32_t ScrollbarThumbLen(uint32_t trackLen, uint32_t contentH);
uint32_t ScrollbarThumbStart(uint32_t trackLen, uint32_t contentH, int32_t scrollY);

#endif