#include <gtest/gtest.h>

#include "app/HeroState.h"

TEST(HeroState, HoverLeaveReturnsToPinned) {
  cy::HeroState s;
  EXPECT_EQ(s.mode(), cy::HeroState::Mode::Default);
  s.hover("a");
  EXPECT_EQ(s.mode(), cy::HeroState::Mode::Preview);
  EXPECT_EQ(s.currentId(), "a");
  s.leave();
  EXPECT_EQ(s.mode(), cy::HeroState::Mode::Default);

  s.click("a");
  EXPECT_EQ(s.mode(), cy::HeroState::Mode::Pinned);
  EXPECT_EQ(s.pinnedId(), "a");
  s.hover("b");
  EXPECT_EQ(s.currentId(), "b");
  s.leave();
  EXPECT_EQ(s.currentId(), "a");
  s.clear();
  EXPECT_EQ(s.mode(), cy::HeroState::Mode::Default);
}
