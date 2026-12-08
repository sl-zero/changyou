#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <windows.h>

#include "core/Ids.h"

struct TempDir {
  std::filesystem::path p;
  TempDir() {
    static int counter = 0;
    p = std::filesystem::temp_directory_path() /
        ("changyou_test_" + std::to_string(GetCurrentProcessId()) + "_" +
         std::to_string(++counter));
    std::filesystem::create_directories(p);
  }
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
  }
  std::filesystem::path path() const { return p; }
};

inline void writeFile(const std::filesystem::path& p, const std::string& content) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
}
