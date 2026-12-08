#include <gtest/gtest.h>
#include <fstream>
#include "core/Logger.h"
#include "TestUtils.h"

TEST(Logger, WritesMessage) {
  TempDir tmp;
  const auto log = tmp.path() / "app.log";
  cy::Logger::init(log);
  cy::Logger::info("hello 畅游");
  std::ifstream in(log);
  std::string line;
  std::getline(in, line);
  EXPECT_NE(line.find("hello 畅游"), std::string::npos);
}
