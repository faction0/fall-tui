#include "widgets.hpp"

namespace {
  bool IsVisibleHit(uint32_t iid, const fat::Area &area, const fat::Area &clip, const mouseInput &input) {
    if (input.col > Frame::size.w || input.row > Frame::size.h)
      return false;

    // Ignore inputs outside the current clip area (e.g., outside a window).
    if (input.col < clip.x || input.col >= clip.x + clip.w || input.row < clip.y ||
        input.row >= clip.y + clip.h)
      return false;

    if (input.col < area.x || input.col >= area.x + area.w || input.row < area.y ||
        input.row >= area.y + area.h)
      return false;

    return IsWidgetInputAllowed(iid, input);
  }
}  // namespace

bool WidgetBase::Clicked() const {
  if (!this->props.visible || !this->props.enabled)
    return false;
  // Area member order is w, h, x, y (inherits Size then Position).
  bool clicked = false;

  const fat::Area  fallbackClip = {Frame::size.w, Frame::size.h, 1, 1};
  const fat::Area &clip         = (Frame::clip.w && Frame::clip.h) ? Frame::clip : fallbackClip;

  for (const auto &input : Frame::inputs) {
    if (input.action == MouseAction_LEFTPRESS) {
      if (IsVisibleHit(this->iid, this->a, clip, input)) {
        Frame::pressedWidgetActive = true;
        Frame::pressedWidgetIID    = this->iid;
      }
    } else if (input.action == MouseAction_RELEASE) {
      if (Frame::pressedWidgetActive && Frame::pressedWidgetIID == this->iid) {
        Frame::pressedWidgetActive = false;
        if (IsVisibleHit(this->iid, this->a, clip, input))
          clicked = true;
      }
    }
  }

  return clicked;
}

bool WidgetBase::Different(const WidgetBase* o) const {
  return (this->a.x != o->a.x || this->a.y != o->a.y || this->a.w != o->a.w || this->a.h != o->a.h ||
          this->props != o->props);
}
