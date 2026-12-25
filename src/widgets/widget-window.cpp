#include "widgets.hpp"

namespace {
  constexpr const char* SCROLL_TRACK_GLYPH = "\xE2\x96\x91";  // U+2591 light shade
  constexpr const char* SCROLL_THUMB_GLYPH = "\xE2\x96\x88";  // U+2588 full block
}

uint32_t ScrollbarThumbLen(uint32_t trackLen, uint32_t contentH) {
  if (trackLen == 0 || contentH <= trackLen)
    return trackLen;

  uint32_t thumbLen = MulDivRound(trackLen, trackLen, contentH);
  if (thumbLen < 1)
    thumbLen = 1;
  if (thumbLen > trackLen)
    thumbLen = trackLen;
  return thumbLen;
}

uint32_t ScrollbarThumbStart(uint32_t trackLen, uint32_t contentH, int32_t scrollY) {
  if (trackLen == 0 || contentH <= trackLen)
    return 0;

  const uint32_t thumbLen    = ScrollbarThumbLen(trackLen, contentH);
  const uint32_t maxThumbPos = trackLen - thumbLen;
  const uint32_t maxScroll   = contentH - trackLen;
  if (maxThumbPos == 0)
    return 0;

  const uint32_t clampedScroll = scrollY < 0 ? 0 : std::min(static_cast<uint32_t>(scrollY), maxScroll);

  uint32_t thumbStart = MulDivRound(clampedScroll, maxThumbPos, maxScroll);
  if (thumbStart > maxThumbPos)
    thumbStart = maxThumbPos;
  return thumbStart;
}

WindowWidget::WindowWidget(uint32_t      id,
                           std::string   title,
                           fat::Size     size,
                           fat::Position pos,
                           uint32_t      contentH,
                           int32_t       scrollY) {
  using namespace Charset::Indexes;

  const auto &SET = Charset::SETS.at(0);

  this->a.x = pos.x;
  this->a.y = pos.y;

  // The area covers the border, so a size of zero is still a two by two box.
  this->a.w = SaturatingAdd32(size.w, 2);
  this->a.h = SaturatingAdd32(size.h, 2);

  this->iid = currentWidgetIID++;
  this->uid = id;

  // Cut the title down to the interior width, counting characters rather than
  // bytes so multi-byte titles are not sliced in the middle of a glyph.
  if (size.w == 0) {
    title.clear();
  } else {
    const auto titleSizes = StringSizes(title);

    if (titleSizes.at(1) > size.w) {
      const auto cutTitle = StringSizes(title, size.w);
      title.resize(cutTitle.at(0));
    }
  }

  const uint32_t titleCells = static_cast<uint32_t>(StringSizes(title).at(1));

  // One space on each side keeps the title off the border. Very narrow windows
  // cannot afford them, so the title simply takes the whole interior.
  const bool     isSpaced = SaturatingAdd32(titleCells, 2) <= size.w;
  const uint32_t block    = SaturatingAdd32(titleCells, isSpaced ? 2 : 0);

  const uint32_t left  = (size.w - block) / 2;
  const uint32_t right = size.w - block - left;

  const bool     HasScrollbar = contentH > size.h && size.h > 0;
  const uint32_t thumbLen     = HasScrollbar ? ScrollbarThumbLen(size.h, contentH) : 0;
  const uint32_t thumbStart   = HasScrollbar ? ScrollbarThumbStart(size.h, contentH, scrollY) : 0;

  this->str = "";

  this->str.append(&SET[TL], 3);
  for (uint32_t i = 0; i < left; i++) this->str.append(&SET[H], 3);
  if (isSpaced)
    this->str += " ";
  this->str += title;
  if (isSpaced)
    this->str += " ";
  for (uint32_t i = 0; i < right; i++) this->str.append(&SET[H], 3);
  this->str.append(&SET[TR], 3);

  for (uint32_t r = 0; r < size.h; r++) {
    this->str.append(VT_CUR_POS(this->a.x, SaturatingAdd32(this->a.y, SaturatingAdd32(1, r))));
    this->str.append(&SET[V], 3);
    this->str.append(size.w, ' ');
    if (HasScrollbar) {
      const bool InThumb = r >= thumbStart && r - thumbStart < thumbLen;
      this->str.append(InThumb ? SCROLL_THUMB_GLYPH : SCROLL_TRACK_GLYPH);
    } else {
      this->str.append(&SET[V], 3);
    }
  }

  this->str.append(VT_CUR_POS(this->a.x, SaturatingAdd32(this->a.y, SaturatingAdd32(size.h, 1))));
  this->str.append(&SET[BL], 3);
  for (uint32_t i = 0; i < size.w; i++) this->str.append(&SET[H], 3);
  this->str.append(&SET[BR], 3);
}

bool WindowWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}
