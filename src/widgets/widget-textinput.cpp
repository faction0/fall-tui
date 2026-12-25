#include "widgets.hpp"
#include <algorithm>
#include <map>
#include <string>

namespace {
  struct TextInputState {
    size_t cursorPos    = 0;
    size_t scrollOffset = 0;
  };

  std::map<uint32_t, TextInputState> textInputStates;

  std::string SliceFit(const std::string &src, size_t start, size_t maxLen) {
    return (start >= src.size() || maxLen == 0) ? std::string {} : src.substr(start, maxLen);
  }
}  // namespace

TextInputWidget::TextInputWidget(uint32_t               id,
                                 std::string*           text,
                                 uint32_t               width,
                                 const fat::Properties &props) {
  this->props = props;
  this->a.x   = Frame::cur.x;
  this->a.y   = Frame::cur.y;
  this->a.w   = width;
  this->a.h   = 1;
  this->iid   = currentWidgetIID++;
  this->uid   = id;

  const bool     IsFramed      = width >= 3;
  const uint32_t interiorW     = IsFramed ? width - 2 : width;
  const uint32_t interiorStart = this->a.x + (IsFramed ? 1 : 0);

  TextInputState &state = textInputStates[id];
  if (text && state.cursorPos > text->size())
    state.cursorPos = text->size();

  const fat::Area  fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
  const fat::Area &clip         = (Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip;

  if (text && this->props.visible && this->props.enabled) {
    const std::string oldText = *text;

    for (const auto &i : Frame::inputs) {
      if (i.action != MouseAction_LEFTPRESS)
        continue;
      if (i.col > Frame::size.w || i.row > Frame::size.h)
        continue;

      const bool InClip =
        i.col >= clip.x && i.col < clip.x + clip.w && i.row >= clip.y && i.row < clip.y + clip.h;
      const bool InWidget = i.col >= this->a.x && i.col < this->a.x + this->a.w && i.row == this->a.y;

      if (InClip && InWidget && IsWidgetInputAllowed(this->iid, i)) {
        Frame::hasFocusedTextInput = true;
        Frame::focusedTextInputID  = id;
        const size_t clickOff      = i.col > interiorStart ? size_t(i.col - interiorStart) : 0;
        const size_t targetPos     = state.scrollOffset + clickOff;
        state.cursorPos            = std::min(targetPos, text->size());
      } else if (Frame::hasFocusedTextInput && Frame::focusedTextInputID == id) {
        Frame::hasFocusedTextInput = false;
      }
    }

    const bool isFocused = Frame::hasFocusedTextInput && Frame::focusedTextInputID == id;
    if (isFocused) {
      for (const auto &k : Frame::keyInputs) {
        switch (k.action) {
          case KeyAction_CHAR :
            if (k.ch >= 32 && k.ch <= 126) {
              text->insert(text->begin() + static_cast<std::ptrdiff_t>(state.cursorPos), k.ch);
              state.cursorPos++;
            }
            break;
          case KeyAction_BACKSPACE :
            if (state.cursorPos > 0) {
              text->erase(state.cursorPos - 1, 1);
              state.cursorPos--;
            }
            break;
          case KeyAction_DELETE :
            if (state.cursorPos < text->size())
              text->erase(state.cursorPos, 1);
            break;
          case KeyAction_LEFT :
            if (state.cursorPos > 0)
              state.cursorPos--;
            break;
          case KeyAction_RIGHT :
            if (state.cursorPos < text->size())
              state.cursorPos++;
            break;
          default : break;
        }
      }
    }

    this->changed = (*text != oldText);
  }

  const bool        isFocused = Frame::hasFocusedTextInput && Frame::focusedTextInputID == id &&
                                this->props.visible && this->props.enabled;
  const std::string content   = text ? *text : "";

  if (state.cursorPos > content.size())
    state.cursorPos = content.size();

  // Keep cursor visible inside the viewport.
  if (interiorW > 0) {
    if (state.cursorPos < state.scrollOffset) {
      state.scrollOffset = state.cursorPos;
    } else if (state.cursorPos >= state.scrollOffset + interiorW) {
      state.scrollOffset = state.cursorPos - interiorW + 1;
    }
  } else {
    state.scrollOffset = 0;
  }

  const std::string visContent = SliceFit(content, state.scrollOffset, interiorW);
  const size_t      cursorCol =
    (state.cursorPos >= state.scrollOffset) ? (state.cursorPos - state.scrollOffset) : 0;

  this->str = "";
  if (IsFramed)
    this->str += '[';

  for (uint32_t col = 0; col < interiorW; col++) {
    const char c = col < visContent.size() ? visContent.at(col) : ' ';
    if (isFocused && col == cursorCol) {
      this->str += "\033[7m";
      this->str += c;
      this->str += "\033[27m";
    } else {
      this->str += c;
    }
  }

  if (IsFramed)
    this->str += ']';

  Frame::cur.y++;
}

bool TextInputWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}