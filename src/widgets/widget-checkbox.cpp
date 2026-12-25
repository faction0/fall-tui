#include "widgets.hpp"

CheckboxWidget::CheckboxWidget(std::string label, bool* checked, const fat::Properties &props) {
  this->props           = props;
  const uint32_t labelW = label.empty() ? 0 : 1 + static_cast<uint32_t>(StringSizes(label).at(1));

  this->a.x = Frame::cur.x;
  this->a.y = Frame::cur.y;
  this->a.w = 3 + labelW;
  this->a.h = 1;

  this->iid = currentWidgetIID++;

  if (checked && this->Clicked()) {
    *checked      = !*checked;
    this->toggled = true;
  }

  this->str = checked && *checked ? "[x]" : "[ ]";
  if (!label.empty()) {
    this->str += ' ';
    this->str.append(label);
  }

  Frame::cur.y++;
}

bool CheckboxWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}