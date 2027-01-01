#pragma once

#include <filesystem>
#include <string>

#include "core/Result.h"

namespace cy::path {

// UTF-8 <-> UTF-16 conversion helpers. All public core APIs use UTF-8 strings;
// these are the boundary to Win32 wide-character APIs.
std::wstring utf8ToWide(const std::string& utf8);
std::string wideToUtf8(const std::wstring& wide);

std::filesystem::path fromUtf8(const std::string& utf8);
std::string toUtf8(const std::filesystem::path& path);

enum class KnownFolder {
  Documents,
  SavedGames,
  RoamingAppData,
  LocalAppData,
  ProgramData,
};

// Resolves a well-known Windows folder for the current user.
Result<std::filesystem::path> knownFolderPath(KnownFolder folder);

// Quotes a single command-line argument according to the Windows
// CommandLineToArgvW rules when it contains spaces, tabs, or quotes.
std::string quoteArg(const std::string& arg);

// Produces a case-insensitive, slash-normalized form for comparing paths.
std::string normalizeForCompare(const std::string& path);

// Join an already-normalized root with a relative name from enumeration
// or ReadDirectoryChangesW, without a filesystem lookup for each event.
std::string childComparisonKey(const std::string& root,
                               const std::filesystem::path& relative);

// Both keys must already be normalized. An empty root excludes nothing.
bool isSameOrChildKey(const std::string& key, const std::string& root);

}  // namespace cy::path
