#include "widgets.hpp"

namespace {
  // Pads `text` to `width` characters. Extra space goes to the right.
  std::string Centered(const std::string &text, uint32_t width) {
    const uint32_t cells = static_cast<uint32_t>(StringSizes(text).at(1));

    if (cells >= width)
      return text;

    const uint32_t pad   = width - cells;
    const uint32_t left  = pad / 2;
    const uint32_t right = pad - left;

    return std::string(left, ' ') + text + std::string(right, ' ');
  }
}  // namespace

ButtonWidget::ButtonWidget(std::string s) {
  const auto start = Frame::cur;

  const uint32_t labelCells = static_cast<uint32_t>(StringSizes(s).at(1));
  const uint32_t interior   = labelCells + 2;

  // Rect is only borrowed for its glyphs; put the widget counter back so the
  // button gets the next id and prevent an id gap.
  const uint32_t   beforeBox = currentWidgetIID;
  const RectWidget box({interior, 1});
  currentWidgetIID = beforeBox;

  this->iid = currentWidgetIID++;

  this->a = box.a;

  this->str = box.str;
  this->str.append(VT_CUR_POS(start.x + 1, start.y + 1));
  this->str.append(Centered(s, interior));
}

bool ButtonWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}
