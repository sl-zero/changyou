#include "core/ProcessLauncher.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>

#include "core/PathUtils.h"

namespace cy {
namespace {

// Formats a Win32 error code into a readable UTF-8 string that names the API.
std::string win32Error(const char* api, DWORD code) {
  wchar_t* buffer = nullptr;
  const DWORD length = FormatMessageW(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
      reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
  std::wstring message;
  if (length > 0 && buffer != nullptr) message.assign(buffer, length);
  if (buffer != nullptr) LocalFree(buffer);
  while (!message.empty() &&
         (message.back() == L'\r' || message.back() == L'\n' ||
          message.back() == L' ' || message.back() == L'\t' ||
          message.back() == L'.')) {
    message.pop_back();
  }
  std::string text = path::wideToUtf8(message);
  if (text.empty()) text = "unknown error";
  return std::string(api) + " failed: " + text + " (Win32 error " +
         std::to_string(code) + ")";
}

}  // namespace

LaunchHandle::LaunchHandle(LaunchHandle&& other) noexcept
    : job(other.job), pid(other.pid) {
  other.job = nullptr;
  other.pid = 0;
}

LaunchHandle& LaunchHandle::operator=(LaunchHandle&& other) noexcept {
  if (this != &other) {
    close();
    job = other.job;
    pid = other.pid;
    other.job = nullptr;
    other.pid = 0;
  }
  return *this;
}

LaunchHandle::~LaunchHandle() { close(); }

void LaunchHandle::close() {
  if (job != nullptr) {
    CloseHandle(static_cast<HANDLE>(job));
    job = nullptr;
  }
  pid = 0;
}

Result<LaunchHandle> launchProcess(const LaunchRequest& request) {
  if (request.executable.empty()) {
    return Result<LaunchHandle>::failure("executable path is empty");
  }

  const std::filesystem::path exePath = path::fromUtf8(request.executable);
  const std::filesystem::path workingDir =
      request.workingDirectory.empty() ? exePath.parent_path()
                                      : path::fromUtf8(request.workingDirectory);

  const std::string commandLineUtf8 =
      path::quoteArg(request.executable) + " " + request.arguments;
  std::wstring commandLine = path::utf8ToWide(commandLineUtf8);
  const std::wstring applicationName = exePath.wstring();
  const std::wstring currentDirectory = workingDir.wstring();

  STARTUPINFOW startupInfo{};
  startupInfo.cb = sizeof(startupInfo);
  PROCESS_INFORMATION processInfo{};

  // CREATE_SUSPENDED closes the race where the game could spawn children
  // before it is assigned to the job. The thread is resumed after assignment.
  // CREATE_UNICODE_ENVIRONMENT keeps the inherited environment block in UTF-16.
  const DWORD creationFlags = CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED;
  if (!CreateProcessW(applicationName.c_str(), commandLine.data(), nullptr,
                      nullptr, FALSE, creationFlags, nullptr,
                      currentDirectory.empty() ? nullptr
                                               : currentDirectory.c_str(),
                      &startupInfo, &processInfo)) {
    return Result<LaunchHandle>::failure(
        win32Error("CreateProcessW", GetLastError()));
  }

  // No JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE: destroying the handle must not kill
  // the game. Children created by the game inherit membership automatically.
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job == nullptr) {
    const DWORD error = GetLastError();
    TerminateProcess(processInfo.hProcess, 1);
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    return Result<LaunchHandle>::failure(win32Error("CreateJobObjectW", error));
  }

  if (!AssignProcessToJobObject(job, processInfo.hProcess)) {
    const DWORD error = GetLastError();
    TerminateProcess(processInfo.hProcess, 1);
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    CloseHandle(job);
    return Result<LaunchHandle>::failure(
        win32Error("AssignProcessToJobObject", error));
  }

  if (ResumeThread(processInfo.hThread) == static_cast<DWORD>(-1)) {
    const DWORD error = GetLastError();
    TerminateProcess(processInfo.hProcess, 1);
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    CloseHandle(job);
    return Result<LaunchHandle>::failure(win32Error("ResumeThread", error));
  }

  LaunchHandle handle;
  handle.job = job;
  handle.pid = static_cast<uint32_t>(processInfo.dwProcessId);
  CloseHandle(processInfo.hThread);
  CloseHandle(processInfo.hProcess);
  return Result<LaunchHandle>::success(std::move(handle));
}

VoidResult waitForProcessTree(void* job,
                              const std::function<bool()>& shouldCancel,
                              int pollMs) {
  if (job == nullptr) {
    return VoidResult::failure("job handle is null");
  }
  const HANDLE jobHandle = static_cast<HANDLE>(job);
  const DWORD sleepMs = static_cast<DWORD>((std::max)(0, pollMs));

  for (;;) {
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
    if (!QueryInformationJobObject(jobHandle, JobObjectBasicAccountingInformation,
                                   &accounting, sizeof(accounting), nullptr)) {
      return VoidResult::failure(
          win32Error("QueryInformationJobObject", GetLastError()));
    }
    if (accounting.ActiveProcesses == 0) {
      return VoidResult::success();
    }
    if (shouldCancel && shouldCancel()) {
      return VoidResult::failure("cancelled");
    }
    Sleep(sleepMs);
  }
}

bool isProcessRunning(uint32_t pid) {
  if (pid == 0) return false;
  const HANDLE process =
      OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                  static_cast<DWORD>(pid));
  if (process == nullptr) return false;
  const DWORD result = WaitForSingleObject(process, 0);
  CloseHandle(process);
  return result == WAIT_TIMEOUT;
}

}  // namespace cy
