#include "widgets.hpp"
#include <limits>

namespace {
  bool     activeSlider   = false;
  uint32_t activeSliderId = 0;

  int32_t ClampVal(int32_t val, int32_t minVal, int32_t maxVal) {
    return val < minVal ? minVal : (val > maxVal ? maxVal : val);
  }

  int32_t AddOffset(int32_t base, uint32_t offset) {
    if (base >= 0)
      return base + static_cast<int32_t>(offset);

    const uint32_t negativeBase = static_cast<uint32_t>(-(base + 1)) + 1;
    if (offset < negativeBase) {
      const uint32_t magnitude = negativeBase - offset;
      return magnitude == (uint32_t {1} << 31) ? std::numeric_limits<int32_t>::min()
                                               : -static_cast<int32_t>(magnitude);
    }
    return static_cast<int32_t>(offset - negativeBase);
  }

  int32_t ValueFromCol(uint32_t col, uint32_t trackStart, uint32_t trackLen, int32_t minVal, int32_t maxVal) {
    if (maxVal <= minVal || trackLen <= 1)
      return minVal;
    const uint32_t range = static_cast<uint32_t>(maxVal) - static_cast<uint32_t>(minVal);

    const uint32_t pos = col < trackStart ? 0 : std::min(col - trackStart, trackLen - 1);
    const uint32_t off = MulDivRound(pos, range, trackLen - 1);

    return AddOffset(minVal, off);
  }
}  // namespace

SliderWidget::SliderWidget(uint32_t               id,
                           int32_t*               var,
                           int32_t                min,
                           int32_t                max,
                           uint32_t               width,
                           const fat::Properties &props) {
  this->props = props;
  using namespace Charset::Indexes;

  const auto &SET = Charset::SETS.at(0);

  this->a.x = Frame::cur.x;
  this->a.y = Frame::cur.y;
  this->a.w = width;
  this->a.h = 1;

  this->iid = currentWidgetIID++;
  this->uid = id;

  const bool     isFramed   = width >= 3;
  const uint32_t trackLen   = isFramed ? width - 2 : width;
  const uint32_t trackStart = SaturatingAdd32(this->a.x, isFramed ? 1 : 0);

  const fat::Area  fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
  const fat::Area &clip         = (Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip;

  if (var && this->props.visible && this->props.enabled) {
    const int32_t oldV = ClampVal(*var, min, max);
    *var               = oldV;

    for (const auto &i : Frame::inputs) {
      if (i.col > Frame::size.w || i.row > Frame::size.h)
        continue;

      if (i.col < clip.x || i.col >= clip.x + clip.w || i.row < clip.y || i.row >= clip.y + clip.h)
        continue;

      if (i.action == MouseAction_LEFTPRESS && i.col >= this->a.x && i.col < this->a.x + this->a.w &&
          i.row == this->a.y && IsWidgetInputAllowed(this->iid, i)) {
        activeSlider   = true;
        activeSliderId = this->uid;
        *var           = ValueFromCol(i.col, trackStart, trackLen, min, max);
      } else if (i.action == MouseAction_LEFTDRAG && activeSlider && activeSliderId == this->uid) {
        *var = ValueFromCol(i.col, trackStart, trackLen, min, max);
      } else if (i.action == MouseAction_RELEASE && activeSlider && activeSliderId == this->uid) {
        activeSlider = false;
      }
    }

    this->changed = (*var != oldV);
  }

  uint32_t       thumb  = 0;
  const int32_t  curVal = var ? ClampVal(*var, min, max) : min;
  const uint32_t range  = max > min ? static_cast<uint32_t>(max) - static_cast<uint32_t>(min) : 0;

  if (range > 0 && trackLen > 1) {
    const uint32_t off = static_cast<uint32_t>(curVal) - static_cast<uint32_t>(min);
    thumb              = MulDivRound(off, trackLen - 1, range);
    if (thumb >= trackLen)
      thumb = trackLen - 1;
  }

  this->str = "";
  if (isFramed)
    this->str += '[';

  for (uint32_t i = 0; i < trackLen; i++) this->str += (i == thumb) ? '#' : '-';

  if (isFramed)
    this->str += ']';

  Frame::cur.y++;
}

bool SliderWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}