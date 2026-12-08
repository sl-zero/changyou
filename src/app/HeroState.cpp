#include "app/HeroState.h"

namespace cy {

HeroState::Mode HeroState::mode() const { return mode_; }

std::string HeroState::currentId() const {
  if (!previewId_.empty()) return previewId_;
  return pinnedId_;
}

std::string HeroState::pinnedId() const { return pinnedId_; }

void HeroState::hover(const std::string& id) {
  // An empty id cannot identify a game; keep the previous state rather than
  // entering an empty preview.
  if (id.empty()) return;
  previewId_ = id;
  mode_ = Mode::Preview;
}

void HeroState::leave() {
  previewId_.clear();
  mode_ = pinnedId_.empty() ? Mode::Default : Mode::Pinned;
}

void HeroState::click(const std::string& id) {
  if (id.empty()) return;
  pinnedId_ = id;
  previewId_.clear();
  mode_ = Mode::Pinned;
}

void HeroState::clear() {
  previewId_.clear();
  pinnedId_.clear();
  mode_ = Mode::Default;
}

}  // namespace cy
