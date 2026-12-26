#include "core/SaveWatch.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <thread>

#include "core/PathUtils.h"
#include "core/SaveLocator.h"

namespace cy {
namespace {

struct Subscription {
  std::filesystem::path root;
  HANDLE dir = INVALID_HANDLE_VALUE;
  OVERLAPPED io{};
  alignas(DWORD) std::array<BYTE, 32768> buffer{};
  bool pending = false;

  ~Subscription() {
    if (pending) {
      CancelIoEx(dir, &io);
      DWORD bytes = 0;
      GetOverlappedResult(dir, &io, &bytes, TRUE);
    }
    if (io.hEvent) CloseHandle(io.hEvent);
    if (dir != INVALID_HANDLE_VALUE) CloseHandle(dir);
  }

  bool open(const std::string& utf8) {
    root = path::fromUtf8(utf8);
    const DWORD attrs = GetFileAttributesW(root.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    dir = CreateFileW(root.c_str(), FILE_LIST_DIRECTORY,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                      nullptr, OPEN_EXISTING,
                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (dir == INVALID_HANDLE_VALUE) return false;
    io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return io.hEvent && arm();
  }

  bool arm() {
    ResetEvent(io.hEvent);
    pending = ReadDirectoryChangesW(
        dir, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
            FILE_NOTIFY_CHANGE_SIZE,
        nullptr, &io, nullptr) != FALSE;
    return pending;
  }

  void collect(std::unordered_set<std::string>& paths) {
    DWORD bytes = 0;
    pending = false;
    // On overflow Windows returns zero bytes. Snapshot comparison is
    // independent, so missed events never suppress timestamp evidence.
    if (!GetOverlappedResult(dir, &io, &bytes, FALSE)) return;
    constexpr auto header = offsetof(FILE_NOTIFY_INFORMATION, FileName);
    for (DWORD offset = 0; offset + header <= bytes && paths.size() < 4096;) {
      const auto* e = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(
          buffer.data() + offset);
      if (e->FileNameLength > bytes - offset - header) break;
      if (e->Action == FILE_ACTION_ADDED || e->Action == FILE_ACTION_MODIFIED ||
          e->Action == FILE_ACTION_RENAMED_NEW_NAME) {
        const std::filesystem::path relative(
            std::wstring(e->FileName, e->FileNameLength / sizeof(wchar_t)));
        if (isDedicatedSaveExtension(path::toUtf8(relative.extension()))) {
          paths.insert(path::normalizeForCompare(path::toUtf8(root / relative)));
        }
      }
      if (!e->NextEntryOffset || e->NextEntryOffset > bytes - offset) break;
      offset += e->NextEntryOffset;
    }
  }
};

}  // namespace

struct SaveWatch::Impl {
  std::vector<std::unique_ptr<Subscription>> subscriptions;
  std::vector<HANDLE> events;
  std::unordered_set<std::string> changed;
  std::thread worker;
  HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);

  explicit Impl(const std::vector<std::string>& roots) {
    if (!done) return;
    events.push_back(done);
    std::unordered_set<std::string> seen;
    for (const auto& root : roots) {
      if (events.size() >= MAXIMUM_WAIT_OBJECTS) break;
      if (!seen.insert(path::normalizeForCompare(root)).second) continue;
      auto sub = std::make_unique<Subscription>();
      if (!sub->open(root)) continue;
      events.push_back(sub->io.hEvent);
      subscriptions.push_back(std::move(sub));
    }
    if (subscriptions.empty()) return;
    try {
      worker = std::thread([this] {
        while (events.size() > 1 && changed.size() < 4096) {
          const DWORD i = WaitForMultipleObjects(static_cast<DWORD>(events.size()),
                                                  events.data(), FALSE, INFINITE);
          if (i == WAIT_OBJECT_0 || i == WAIT_FAILED) break;
          auto& sub = subscriptions[i - 1];
          sub->collect(changed);
          if (!sub->arm()) {
            subscriptions.erase(subscriptions.begin() + i - 1);
            events.erase(events.begin() + i);
          }
        }
        // Include notifications already delivered when the game exited.
        for (auto& sub : subscriptions) {
          if (WaitForSingleObject(sub->io.hEvent, 0) == WAIT_OBJECT_0)
            sub->collect(changed);
        }
      });
    } catch (const std::system_error&) {
      subscriptions.clear();
    }
  }

  void stop() {
    if (worker.joinable()) {
      SetEvent(done);
      worker.join();
    }
    subscriptions.clear();
  }

  ~Impl() {
    stop();
    if (done) CloseHandle(done);
  }
};

SaveWatch::SaveWatch(const std::vector<std::string>& roots)
    : impl_(std::make_unique<Impl>(roots)) {}
SaveWatch::~SaveWatch() = default;

const std::unordered_set<std::string>& SaveWatch::stop() {
  impl_->stop();
  return impl_->changed;
}

}  // namespace cy
