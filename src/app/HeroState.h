#pragma once

#include <string>

namespace cy {

// Tracks which game the hero panel should display. This is a pure state
// machine so the hover/pin transitions can be unit tested without Qt.
//
// Invariants:
// - Preview shows the hovered game without losing the pinned game.
// - Leaving a preview returns to the pinned game when one exists.
// - Pin and clear always resolve to a stable mode.
class HeroState {
 public:
  enum class Mode { Default, Preview, Pinned };

  Mode mode() const;
  // Preview id when previewing, otherwise the pinned id, otherwise empty.
  std::string currentId() const;
  std::string pinnedId() const;

  void hover(const std::string& id);
  void leave();
  void click(const std::string& id);
  void clear();

 private:
  Mode mode_ = Mode::Default;
  std::string previewId_;
  std::string pinnedId_;
};

}  // namespace cy
