#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

static int argInt(const wchar_t* v) { return v ? _wtoi(v) : 0; }

int wmain(int argc, wchar_t** argv) {
  int sleepMs = 500;
  bool spawnChild = false;
  std::wstring saveDir;
  for (int i = 1; i < argc; ++i) {
    const std::wstring a = argv[i];
    if (a == L"--sleep-ms" && i + 1 < argc)
      sleepMs = argInt(argv[++i]);
    else if (a == L"--spawn-child")
      spawnChild = true;
    else if (a == L"--write-save" && i + 1 < argc)
      saveDir = argv[++i];
  }

  if (!saveDir.empty()) {
    Sleep(300);
    std::filesystem::create_directories(saveDir + L"/save");
    std::ofstream(saveDir + L"/save/slot1.sav") << "save";
  }

  if (spawnChild) {
    std::wstring cmd = L"\"" + std::wstring(argv[0]) + L"\" --sleep-ms 1500";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                   nullptr, &si, &pi);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    Sleep(100);
    return 0;
  }

  Sleep(sleepMs);
  return 0;
}
