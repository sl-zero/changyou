#include "core/PathUtils.h"

#include <objbase.h>
#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <sstream>

namespace cy::path {
namespace {

std::wstring multiByteToWide(UINT codePage, const std::string& input) {
  if (input.empty()) return {};
  const int inputLength = static_cast<int>(input.size());
  const int length = MultiByteToWideChar(codePage, 0, input.data(), inputLength,
                                         nullptr, 0);
  if (length <= 0) return {};
  std::wstring output(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(codePage, 0, input.data(), inputLength, output.data(),
                      length);
  return output;
}

std::string wideToMultiByte(UINT codePage, const std::wstring& input) {
  if (input.empty()) return {};
  const int inputLength = static_cast<int>(input.size());
  const int length = WideCharToMultiByte(codePage, 0, input.data(), inputLength,
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) return {};
  std::string output(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(codePage, 0, input.data(), inputLength, output.data(),
                      length, nullptr, nullptr);
  return output;
}

const KNOWNFOLDERID& knownFolderId(KnownFolder folder) {
  switch (folder) {
    case KnownFolder::Documents:
      return FOLDERID_Documents;
    case KnownFolder::SavedGames:
      return FOLDERID_SavedGames;
    case KnownFolder::RoamingAppData:
      return FOLDERID_RoamingAppData;
    case KnownFolder::LocalAppData:
      return FOLDERID_LocalAppData;
    case KnownFolder::ProgramData:
      return FOLDERID_ProgramData;
  }
  return FOLDERID_Documents;
}

bool needsQuoting(const std::string& arg) {
  if (arg.empty()) return true;
  return arg.find_first_of(" \t\"") != std::string::npos;
}

}  // namespace

std::wstring utf8ToWide(const std::string& utf8) {
  return multiByteToWide(CP_UTF8, utf8);
}

std::string wideToUtf8(const std::wstring& wide) {
  return wideToMultiByte(CP_UTF8, wide);
}

std::filesystem::path fromUtf8(const std::string& utf8) {
  return std::filesystem::path(utf8ToWide(utf8));
}

std::string toUtf8(const std::filesystem::path& path) {
  return wideToUtf8(path.wstring());
}

Result<std::filesystem::path> knownFolderPath(KnownFolder folder) {
  PWSTR raw = nullptr;
  const HRESULT hr = SHGetKnownFolderPath(knownFolderId(folder), KF_FLAG_DEFAULT,
                                          nullptr, &raw);
  if (FAILED(hr)) {
    std::ostringstream os;
    os << "SHGetKnownFolderPath failed (hr=0x" << std::hex
       << static_cast<unsigned long>(hr) << ")";
    return Result<std::filesystem::path>::failure(os.str());
  }

  std::filesystem::path result(raw);
  CoTaskMemFree(raw);
  return Result<std::filesystem::path>::success(std::move(result));
}

std::string quoteArg(const std::string& arg) {
  if (!needsQuoting(arg)) return arg;

  std::string out;
  out.reserve(arg.size() + 2);
  out.push_back('"');

  std::size_t backslashes = 0;
  for (const char c : arg) {
    if (c == '\\') {
      ++backslashes;
      continue;
    }
    if (c == '"') {
      out.append(backslashes * 2 + 1, '\\');
      out.push_back('"');
      backslashes = 0;
      continue;
    }
    out.append(backslashes, '\\');
    backslashes = 0;
    out.push_back(c);
  }
  out.append(backslashes * 2, '\\');
  out.push_back('"');
  return out;
}

std::string normalizeForCompare(const std::string& path) {
  const std::filesystem::path original = fromUtf8(path);

  std::error_code ec;
  std::filesystem::path canonical =
      std::filesystem::weakly_canonical(original, ec);
  if (ec) canonical = original.lexically_normal();

  std::wstring wide = canonical.wstring();
  if (!wide.empty()) {
    CharLowerBuffW(wide.data(), static_cast<DWORD>(wide.size()));
  }

  std::string normalized = wideToUtf8(wide);
  std::replace(normalized.begin(), normalized.end(), '\\', '/');

  // Drop a trailing separator except for a drive root such as "c:/".
  while (normalized.size() > 1 && normalized.back() == '/' &&
         !(normalized.size() == 3 && normalized[1] == ':')) {
    normalized.pop_back();
  }
  return normalized;
}

std::string childComparisonKey(const std::string& root,
                               const std::filesystem::path& relative) {
  std::wstring name = relative.native();
  if (!name.empty()) CharLowerBuffW(name.data(), static_cast<DWORD>(name.size()));
  std::replace(name.begin(), name.end(), L'\\', L'/');
  return root + (root.ends_with('/') ? "" : "/") + wideToUtf8(name);
}

bool isSameOrChildKey(const std::string& key, const std::string& root) {
  return !root.empty() && key.starts_with(root) &&
         (key.size() == root.size() || root.ends_with('/') || key[root.size()] == '/');
}

}  // namespace cy::path
