#pragma once

#include <filesystem>
#include <string>

#include "core/Result.h"

namespace cy {

// Produces and stores cover art and derived hero images under the data
// directory. Returned paths are relative to the data directory (for example
// "covers/<sha1>.png") so the library file stays portable.
class CoverService {
 public:
  explicit CoverService(std::filesystem::path dataDir);

  // Extracts the large icon embedded in an executable and stores it as PNG.
  // Returns failure when the file has no icon resource.
  Result<std::string> importCoverFromExe(const std::string& exeUtf8);

  // Extracts the large icon as a base64 PNG data URL for lightweight previews
  // (candidate rows). Returns failure when the file has no icon resource.
  Result<std::string> exeIconDataUrl(const std::string& exeUtf8);

  // Loads a user-selected image, keeps it within 600x900, and stores it as PNG.
  Result<std::string> importCoverFromFile(const std::string& imageUtf8);

  // Center-crops the cover to 16:9, scales it to 1280x720 and blurs it offline.
  // Stores WebP when the Qt image plugin is available and falls back to PNG.
  Result<std::string> generateHero(const std::string& coverRelativePath);

 private:
  std::filesystem::path dataDir_;
};

}  // namespace cy
