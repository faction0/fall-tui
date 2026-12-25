#include "widgets.hpp"
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace {
  struct DropdownState {
    bool open = false;
  };

  std::map<uint32_t, DropdownState> dropdownStates;

  std::string FitLabel(const std::string &text, uint32_t targetWidth) {
    if (targetWidth == 0)
      return {};

    const auto sizes = StringSizes(text);
    if (sizes[1] > targetWidth) {
      std::string    trimmedText  = text.substr(0, StringSizes(text, targetWidth).at(0));
      const uint32_t trimmedCells = static_cast<uint32_t>(StringSizes(trimmedText).at(1));
      if (trimmedCells < targetWidth)
        trimmedText.append(targetWidth - trimmedCells, ' ');
      return trimmedText;
    }

    const uint32_t cells = static_cast<uint32_t>(sizes.at(1));
    return text + std::string(targetWidth - cells, ' ');
  }
}  // namespace

uint32_t DropdownWidth(const std::vector<std::string> &options, uint32_t requestedWidth) {
  if (requestedWidth > 0)
    return requestedWidth < 4 ? 4 : requestedWidth;

  uint32_t maxCells = 0;
  for (const auto &opt : options) {
    const uint32_t cells = static_cast<uint32_t>(StringSizes(opt).at(1));
    if (cells > maxCells)
      maxCells = cells;
  }

  // Room for "[ " / "> " + label + " v]" -> label + 4 cells.
  const uint32_t finalSize = maxCells + 4;
  return finalSize < 10 ? 10 : finalSize;
}

DropdownWidget::DropdownWidget(uint32_t                        id,
                               const std::vector<std::string> &options,
                               int32_t*                        selectedIndex,
                               uint32_t                        width,
                               const fat::Properties          &props) {
  const uint32_t headerW = DropdownWidth(options, width);
  const uint32_t headerX = Frame::cur.x;
  const uint32_t headerY = Frame::cur.y;

  this->props = props;
  this->a.x   = headerX;
  this->a.y   = headerY;
  this->a.w   = headerW;
  this->iid   = currentWidgetIID++;
  this->uid   = id;

  DropdownState &state       = dropdownStates[id];
  const int32_t  optionsSize = static_cast<int32_t>(options.size());

  int32_t curIdx = -1;
  if (selectedIndex && !options.empty()) {
    curIdx = *selectedIndex;
    if (curIdx < 0)
      curIdx = 0;
    else if (curIdx >= optionsSize)
      curIdx = optionsSize - 1;
    *selectedIndex = curIdx;
  }

  const fat::Area  fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
  const fat::Area &clip         = (Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip;

  if (this->props.visible && this->props.enabled) {
    const int32_t oldIdx = curIdx;

    for (const auto &i : Frame::inputs) {
      if (i.action != MouseAction_LEFTPRESS)
        continue;
      if (i.col > Frame::size.w || i.row > Frame::size.h)
        continue;

      const bool InClip =
        i.col >= clip.x && i.col < clip.x + clip.w && i.row >= clip.y && i.row < clip.y + clip.h;
      const bool InHeader = i.col >= headerX && i.col < headerX + headerW && i.row == headerY;

      if (InClip && InHeader && IsWidgetInputAllowed(this->iid, i)) {
        state.open = !state.open;
      } else if (state.open) {
        const uint32_t optStart = headerY + 1;
        const uint32_t optEnd   = optStart + optionsSize;
        const bool     InOptions =
          i.col >= headerX && i.col < headerX + headerW && i.row >= optStart && i.row < optEnd;

        if (InOptions && IsWidgetInputAllowed(this->iid, i)) {
          const int32_t PICKED = static_cast<int32_t>(i.row - optStart);
          if (selectedIndex) {
            *selectedIndex = PICKED;
            curIdx         = PICKED;
          }
          state.open = false;
        } else {
          state.open = false;
        }
      }
    }

    if (selectedIndex && curIdx != oldIdx)
      this->changed = true;
  }

  const bool ISOPEN = state.open && !options.empty() && this->props.visible && this->props.enabled;
  this->overlay     = ISOPEN;

  const uint32_t    HEADERLABELW = headerW > 4 ? headerW - 4 : 0;
  std::string       headerStr    = "[";
  const std::string SELECTEDTEXT =
    (curIdx >= 0 && curIdx < optionsSize) ? options[static_cast<size_t>(curIdx)] : "";

  headerStr.append(FitLabel(SELECTEDTEXT, HEADERLABELW));
  headerStr += ' ';
  headerStr += ISOPEN ? '^' : 'v';
  headerStr += ']';

  if (!ISOPEN) {
    this->a.h = 1;
    this->str = std::move(headerStr);
    Frame::cur.y += 1;
    return;
  }

  // Surround the open dropdown with 1 empty cell on left, right, and bottom.
  const uint32_t LEFTX  = headerX > 1 ? headerX - 1 : headerX;
  const uint32_t RIGHTX = headerX + headerW <= Frame::size.w ? headerX + headerW : headerX + headerW - 1;
  const uint32_t BOTRAW = headerY + 1 + static_cast<uint32_t>(options.size());
  const uint32_t BOTY   = BOTRAW <= Frame::size.h ? BOTRAW : Frame::size.h;
  const uint32_t PADW   = RIGHTX - LEFTX + 1;
  const uint32_t PADH   = BOTY >= headerY ? BOTY - headerY + 1 : 1;

  this->a = {PADW, PADH, LEFTX, headerY};

  const std::string BLANKROW(PADW, ' ');
  const std::string PADLEFT  = headerX > 1 ? " " : "";
  const std::string PADRIGHT = headerX + headerW <= Frame::size.w ? " " : "";

  this->str.clear();
  this->str.append(PADLEFT);
  this->str.append(headerStr);
  this->str.append(PADRIGHT);

  const uint32_t OPTLABELW = headerW > 3 ? headerW - 3 : 0;
  for (size_t r = 0; r < options.size(); r++) {
    const uint32_t ROWY = headerY + 1 + static_cast<uint32_t>(r);
    if (ROWY > BOTY)
      break;
    const bool ISSEL = static_cast<int32_t>(r) == curIdx;
    this->str.append(VT_CUR_POS(LEFTX, ROWY));
    this->str.append(PADLEFT);
    this->str += '|';
    this->str += ISSEL ? '>' : ' ';
    this->str.append(FitLabel(options[r], OPTLABELW));
    this->str += '|';
    this->str.append(PADRIGHT);
  }

  if (BOTRAW <= Frame::size.h) {
    this->str.append(VT_CUR_POS(LEFTX, BOTRAW));
    this->str.append(BLANKROW);
  }

  Frame::cur.y += 1 + static_cast<uint32_t>(options.size());
}

bool DropdownWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}