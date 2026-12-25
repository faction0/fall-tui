#include "widgets.hpp"

RectWidget::RectWidget(const uint32_t id, fat::Size size) {
  using namespace Charset::Indexes;

  this->a.x = Frame::cur.x;
  this->a.y = Frame::cur.y;

  // The area covers the drawn box, borders included, so hit-testing, erasing
  // and SameLine() all line up with what ends up on screen.
  this->a.w = SaturatingAdd32(size.w, 2);
  this->a.h = SaturatingAdd32(size.h, 2);

  this->iid = currentWidgetIID++;
  this->uid = id;

  const auto &set = Charset::SETS[0];
  this->str       = "";

  this->str.append(&set[TL], 3);
  for (uint32_t i = 0; i < size.w; i++) {
    this->str.append(&set[H], 3);
  }
  this->str.append(&set[TR], 3);

  this->str.append(VT_CUR_POS(this->a.x, ++Frame::cur.y));

  for (uint32_t i = 0; i < size.h; i++) {
    this->str.append(&set[V], 3);
    this->str.append(VT_CUR_MOVE_RIGHT(size.w));
    this->str.append(&set[V], 3);

    this->str.append(VT_CUR_POS(Frame::cur.x, ++Frame::cur.y));
  }

  this->str.append(&set[BL], 3);
  for (uint32_t i = 0; i < size.w; i++) {
    this->str.append(&set[H], 3);
  }
  this->str.append(&set[BR], 3);
  this->str.append(VT_CUR_POS(Frame::cur.x, ++Frame::cur.y));
}

RectWidget::RectWidget(fat::Size size): RectWidget(0, size) {};
