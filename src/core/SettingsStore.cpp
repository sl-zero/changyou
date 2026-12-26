#include "core/SettingsStore.h"

#include <fstream>
#include <system_error>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include "core/PathUtils.h"

namespace cy {
namespace {

constexpr int kSchemaVersion = 1;
using nlohmann::json;

std::string win32Error(const char* action, const std::filesystem::path& path,
                       DWORD code) {
  return std::string(action) + " failed for " + path::toUtf8(path) +
         " (Win32 error " + std::to_string(code) + ")";
}

bool isKnownSortMode(const std::string& mode) {
  return mode == "name" || mode == "recent" || mode == "playtime" ||
         mode == "added";
}

int normalizedRetention(int value) {
  return (value == 0 || value == 5 || value == 10 || value == 20) ? value : 10;
}

}  // namespace

SettingsStore::SettingsStore(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)) {}

AppSettings SettingsStore::load() const {
  AppSettings settings;
  std::ifstream in(settingsPath(), std::ios::binary);
  if (!in) return settings;

  try {
    const json root = json::parse(in);
    if (!root.is_object()) return settings;
    if (root.value("schemaVersion", 0) != kSchemaVersion) return settings;

    if (const auto sort = root.find("sortMode");
        sort != root.end() && sort->is_string()) {
      const std::string mode = sort->get<std::string>();
      if (isKnownSortMode(mode)) settings.sortMode = mode;
    }
    settings.backupRetention =
        normalizedRetention(root.value("backupRetention", 10));
    settings.autoBackup = root.value("autoBackup", false);
    settings.blueAccent = root.value("blueAccent", false);

    if (const auto window = root.find("window");
        window != root.end() && window->is_object()) {
      const int width = window->value("width", 0);
      const int height = window->value("height", 0);
      if (width > 0 && height > 0) {
        settings.hasWindowGeometry = true;
        settings.windowX = window->value("x", 0);
        settings.windowY = window->value("y", 0);
        settings.windowWidth = width;
        settings.windowHeight = height;
      }
    }
  } catch (const std::exception&) {
    return AppSettings{};
  }
  return settings;
}

VoidResult SettingsStore::save(const AppSettings& settings) const {
  std::error_code ec;
  std::filesystem::create_directories(dataDir_, ec);
  if (ec) {
    return VoidResult::failure("cannot create data directory " +
                               path::toUtf8(dataDir_) + ": " + ec.message());
  }

  const std::filesystem::path targetFile = settingsPath();
  const std::filesystem::path tempFile = dataDir_ / "settings.json.tmp";

  json root;
  root["schemaVersion"] = kSchemaVersion;
  root["sortMode"] =
      isKnownSortMode(settings.sortMode) ? settings.sortMode : "added";
  root["backupRetention"] = normalizedRetention(settings.backupRetention);
  root["autoBackup"] = settings.autoBackup;
  root["blueAccent"] = settings.blueAccent;
  if (settings.hasWindowGeometry && settings.windowWidth > 0 &&
      settings.windowHeight > 0) {
    root["window"] = json{{"x", settings.windowX},
                          {"y", settings.windowY},
                          {"width", settings.windowWidth},
                          {"height", settings.windowHeight}};
  }

  const std::string text = root.dump(2);
  {
    std::ofstream out(tempFile, std::ios::binary | std::ios::trunc);
    if (!out) {
      return VoidResult::failure("cannot open " + path::toUtf8(tempFile));
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    out.close();
    if (!out) {
      std::filesystem::remove(tempFile, ec);
      return VoidResult::failure("cannot write " + path::toUtf8(tempFile));
    }
  }

  if (!MoveFileExW(tempFile.wstring().c_str(), targetFile.wstring().c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD code = GetLastError();
    std::filesystem::remove(tempFile, ec);
    return VoidResult::failure(
        win32Error("replacing settings.json", targetFile, code));
  }
  return VoidResult::success();
}

}  // namespace cy
