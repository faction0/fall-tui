#include "widgets.hpp"

TextWidget::TextWidget(std::string str) {
  this->a.x = Frame::cur.x;
  this->a.y = Frame::cur.y;

  if (this->a.x > Frame::size.w || this->a.y > Frame::size.h)
    return;

  this->str = std::move(str);

  this->a.h = 1;
  this->a.w = static_cast<uint32_t>(StringSizes(this->str).at(1));

  this->iid = currentWidgetIID++;

  Frame::cur.y++;
}

bool TextWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}
