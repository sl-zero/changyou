// Opt-in Windows measurements. Only private scratch directories are mutated.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "core/BackupService.h"
#include "core/Ids.h"
#include "core/SaveSnapshot.h"
#include "core/TimeUtils.h"

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using nlohmann::json;

void check(bool ok, const char* operation) {
  if (!ok) throw std::runtime_error(operation);
}

struct Scratch {
  fs::path root;

  Scratch() {
    const auto id = cy::newUuid();
    check(!id.empty(), "uuid");
    root = fs::temp_directory_path() / ("changyou-bench-" + id);
    check(fs::create_directory(root), "scratch creation");
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;

  bool cleanup() noexcept {
    std::error_code ec;
    if (!root.empty()) {
      fs::remove_all(root, ec);
      if (!ec) root.clear();
    }
    return !ec;
  }

  ~Scratch() {
    if (!cleanup()) std::cerr << "scratch cleanup failed\n";
  }
};

long long elapsed(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
}

void report(json data) {
  PROCESS_MEMORY_COUNTERS_EX info{};
  DWORD handles = 0;
  check(GetProcessMemoryInfo(GetCurrentProcess(),
      reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info), sizeof(info)) &&
      GetProcessHandleCount(GetCurrentProcess(), &handles), "resource sampling");
  data["handles"] = handles;
  data["private_KiB"] = info.PrivateUsage / 1024;
  data["peak_commit_KiB"] = info.PeakPagefileUsage / 1024;
  data["peak_working_set_KiB"] = info.PeakWorkingSetSize / 1024;
  std::cout << data.dump() << std::endl;
}

void put(const fs::path& file, const std::string& bytes) {
  std::ofstream out(file, std::ios::binary);
  out.write(bytes.data(), bytes.size());
  out.close();
  check(out.good(), "fixture write");
}

bool identical(const fs::path& a, const fs::path& b) {
  std::ifstream left(a, std::ios::binary), right(b, std::ios::binary);
  if (!left || !right) return false;
  std::array<char, 65536> x, y;
  do {
    left.read(x.data(), x.size());
    right.read(y.data(), y.size());
    if (left.bad() || right.bad() || left.gcount() != right.gcount() ||
        !std::equal(x.begin(), x.begin() + left.gcount(), y.begin())) return false;
  } while (!left.eof() && !right.eof());
  return left.eof() && right.eof();
}

void scan(const fs::path& root) {
  // Include inactive folders and more distinct writes than the watch cap.
  for (int i = 0; i < 1000; ++i) {
    const auto dir = root / std::to_string(i);
    fs::create_directory(dir);
    for (int j = 0; j < 25; ++j) put(dir / (std::to_string(j) + ".txt"), "asset");
  }
  const auto saves = root / "save";
  fs::create_directory(saves);
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(root), cy::path::toUtf8(saves)};
  for (int pass = 0; pass < 4; ++pass) {
    cy::SaveSnapshot snapshot;
    const auto start = cy::time::currentFileTime();
    auto t = Clock::now();
    check(snapshot.captureBefore(opts, start).ok, "baseline");
    const auto baseline = elapsed(t);
    t = Clock::now();
    for (int i = 0; i < 5000; ++i)
      put(saves / (std::to_string(i) + ".sav"), std::to_string(pass));
    const auto burst = elapsed(t);
    t = Clock::now();
    const auto r = snapshot.findCandidates(opts, start, "Example");
    const auto analysis = elapsed(t);
    check(r.ok && r.value.size() == 1 && r.value.front().fileCount == 5000 &&
          r.value.front().changedSave && r.value.front().modifiedDuringSession,
          "snapshot missed a burst or double-counted overlapping roots");
    report({{"phase","scan"},{"pass",pass},{"baseline_ms",baseline},
            {"burst_ms",burst},{"analysis_ms",analysis},{"files",30000}});
  }
}

void soak(const fs::path& root, int seconds, bool mixed) {
  const auto dir = root / "save";
  fs::create_directory(dir);
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(root)};
  const auto started = Clock::now();
  long long reportAt = 0;
  int rounds = 0, writes = 0, restores = 0;
  constexpr std::array<const char*, 8> formats{
      ".sav", ".dat", ".ksd", ".pcsave", ".pcgsave", ".rpgsave", ".rmmzsave", ".save"};
  cy::BackupService service(root / "data");
  cy::Game game;
  game.id = "soak";
  game.savePaths = {{cy::path::toUtf8(dir), "main", true}};
  opts.excludedRoot = cy::path::toUtf8(root / "data/backups");
  cy::SaveWatch continuous(opts.roots, opts.excludedRoot);
  do {
    {
      cy::SaveSnapshot snapshot;
      auto start = cy::time::currentFileTime();
      check(snapshot.captureBefore(opts, start).ok, "baseline");
      for (int i = 0; i < 8; ++i) {
        const auto suffix = mixed ? formats[i] : ".sav";
        put(dir / (std::to_string(writes++ % 64) + suffix), std::to_string(rounds));
      }
      if (rounds % 4 != 0) {
        const auto r = snapshot.findCandidates(opts, start, "Example");
        check(r.ok && !r.value.empty() && r.value.front().changedSave, "missed write");
      }
    }
    if (mixed && rounds % 32 == 0) {
      const auto b = service.createBackup(game, cy::time::nowIso8601());
      check(b.ok, "soak backup");
      const auto dup = service.createBackup(game, cy::time::nowIso8601(), true);
      check(dup.ok && dup.value.id.empty(), "soak dedupe");
      put(dir / "1.dat", "overwritten");
      check(service.restoreBackup(b.value, game.savePaths).ok, "soak restore");
      std::string data;
      std::ifstream(dir / "1.dat") >> data;
      check(data == std::to_string(rounds), "soak mismatch");
      check(service.deleteBackup(game.id, b.value.id).ok, "soak retention");
      ++restores;
    }
    ++rounds;
    if (elapsed(started) >= reportAt) {
      report({{"phase","soak"},{"elapsed_ms",elapsed(started)},
              {"rounds",rounds},{"writes",writes},{"restores",restores}});
      reportAt += 10000;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  } while (elapsed(started) < 1000LL * seconds);
  const auto& changed = continuous.stop();
  const int expected = (std::min)(writes, 64);
  int observed = 0;
  for (int i = 0; i < expected; ++i) {
    const auto suffix = mixed ? formats[i % formats.size()] : ".sav";
    const auto file = dir / (std::to_string(i) + suffix);
    if (changed.contains(cy::path::normalizeForCompare(cy::path::toUtf8(file)))) ++observed;
  }
  report({{"phase","finished"},{"elapsed_ms",elapsed(started)},
          {"rounds",rounds},{"writes",writes},{"observed",observed},
          {"unexpected",changed.size() - observed},{"restores",restores}});
  check(observed == expected && changed.size() == expected, "continuous watch");
}

void archive(const fs::path& root, const fs::path& source) {
  const auto saves = root / "存档";
  fs::create_directory(saves);
  uintmax_t bytes = 0;
  int count = 0;
  for (const auto& entry : fs::directory_iterator(source)) {
    check(entry.is_regular_file() &&
          !(GetFileAttributesW(entry.path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT),
          "samples must be flat regular files");
    const auto copy = saves / entry.path().filename();
    fs::copy_file(entry.path(), copy);
    check(SetFileAttributesW(copy.c_str(), FILE_ATTRIBUTE_NORMAL), "scratch attributes");
    bytes += entry.file_size();
    ++count;
  }
  check(count > 0, "empty sample");
  cy::BackupService service(root / "data");
  cy::Game game;
  game.id = "sample";
  game.savePaths = {{cy::path::toUtf8(saves), "main", true}};
  auto t = Clock::now();
  const auto created = service.createBackup(game, cy::time::nowIso8601());
  check(created.ok && created.value.fileCount == count, "backup");
  report({{"phase","backup"},{"ms",elapsed(t)},{"files",count},
          {"bytes",bytes},{"zip_bytes",created.value.sizeBytes}});
  t = Clock::now();
  const auto same = service.createBackup(game, cy::time::nowIso8601(), true);
  check(same.ok && same.value.id.empty(), "deduplication");
  report({{"phase","dedupe"},{"ms",elapsed(t)}});
  for (const auto& entry : fs::directory_iterator(saves)) {
    put(entry.path(), "overwritten");
  }
  t = Clock::now();
  check(service.restoreBackup(created.value, game.savePaths).ok, "restore");
  const auto restoreMs = elapsed(t);
  int verified = 0;
  for (const auto& entry : fs::directory_iterator(saves)) {
    check(identical(entry.path(), source / entry.path().filename()), "byte mismatch");
    ++verified;
  }
  check(verified == count, "file count mismatch");
  report({{"phase","restore"},{"ms",restoreMs},{"verified",verified}});
}

// Replay an atomic rename with an old timestamp on an already verified
// scratch copy. The folder name is the only retained signal from the layout.
// This is a controlled core ranking check, not an interactive game session.
void replay(const fs::path& root, const fs::path& source) {
  const auto name = source.filename();
  check(!name.empty() && name != "." && name != "..", "sample needs a folder name");
  const auto scene = root / "replay";
  fs::create_directory(scene);
  const auto dir = scene / name;
  fs::rename(root / "存档", dir);
  const auto slot = fs::directory_iterator(dir)->path();
  const auto pending = scene / "pending.tmp";
  fs::rename(slot, pending);
  fs::last_write_time(pending, fs::file_time_type::clock::now() - std::chrono::hours(24));
  for (int i = 0; i < 8; ++i) {
    const auto profile = scene / ("profile-" + std::to_string(i));
    fs::create_directory(profile);
    put(profile / "options.json", "{}");
  }
  cy::SaveSnapshot snapshot;
  cy::SnapshotOptions opts;
  opts.roots = {cy::path::toUtf8(scene)};
  const auto start = cy::time::currentFileTime();
  check(snapshot.captureBefore(opts, start).ok, "replay baseline");
  fs::rename(pending, slot);
  for (int i = 0; i < 8; ++i)
    put(scene / ("profile-" + std::to_string(i)) / "options.json", "{\"a\":1}");
  const auto result = snapshot.findCandidates(opts, start, "");
  check(result.ok, "replay analysis");
  int rank = 0, modified = 0;
  for (const auto& candidate : result.value) {
    if (!candidate.modifiedDuringSession && !candidate.createdDuringSession) continue;
    ++modified;
    if (cy::path::fromUtf8(candidate.path) == dir) rank = modified;
  }
  report({{"phase","replay"},{"rank",rank},{"modified_dirs",modified}});
}

void large(const fs::path& root, bool churn) {
  // Deterministic low-compressibility data. Generation is outside the timer.
  const auto source = root / "source";
  fs::create_directory(source);
  std::mt19937 rng(12345);
  std::array<uint32_t, 16384> block;
  std::ofstream out(source / "big.sav", std::ios::binary);
  for (int i = 0; i < 1600; ++i) {
    std::generate(block.begin(), block.end(), [&] { return rng(); });
    out.write(reinterpret_cast<const char*>(block.data()), sizeof(block));
  }
  out.close();
  check(out.good(), "large fixture");
  if (!churn) {
    archive(root, source);
    return;
  }

  // Synchronize on the staging file, which exists only after enumeration.
  // Adding a new slot here must invalidate publication of the old file set.
  const auto slots = root / "slots";
  fs::create_directory(slots);
  put(slots / "slot.sav", "good");
  cy::BackupService service(root / "data");
  cy::Game game;
  game.id = "churn";
  game.savePaths = {{cy::path::toUtf8(slots), "main", true}};
  auto safe = service.createBackup(game, cy::time::nowIso8601());
  check(safe.ok, "initial archive");
  fs::rename(source / "big.sav", slots / "big.sav");
  const auto archives = root / "data/backups/churn";
  auto task = std::async(std::launch::async, [&] {
    return service.createBackup(game, cy::time::nowIso8601());
  });
  bool injected = false;
  while (!injected && task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) {
    for (const auto& entry : fs::directory_iterator(archives)) {
      if (entry.path().extension() == ".tmp") {
        put(slots / "late.sav", "external change");
        injected = true;
        break;
      }
    }
  }
  auto result = task.get();
  check(injected && !result.ok, "expected change rejection");
  for (const auto& entry : fs::directory_iterator(archives))
    check(entry.path() == cy::path::fromUtf8(safe.value.zipPath), "partial archive leaked");
  put(slots / "slot.sav", "overwrite");
  check(service.restoreBackup(safe.value, game.savePaths).ok, "prior archive");
  std::string restored;
  std::ifstream(slots / "slot.sav") >> restored;
  check(restored == "good" && fs::exists(slots / "late.sav"), "prior content");
  report({{"phase","churn"},{"change_rejected",true},{"prior_restored",true}});
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  try {
    const std::wstring mode = argc > 1 ? argv[1] : L"";
    Scratch scratch;
    if (mode == L"--scan" && argc == 2) scan(scratch.root);
    else if ((mode == L"--large" || mode == L"--churn") && argc == 2)
      large(scratch.root, mode == L"--churn");
    else if (mode == L"--soak" && (argc == 3 || (argc == 4 && std::wstring(argv[3]) == L"mixed"))
             && _wtoi(argv[2]) > 0)
      soak(scratch.root, _wtoi(argv[2]), argc == 4);
    else if (mode == L"--sample" && argc == 3) {
      archive(scratch.root, argv[2]);
      replay(scratch.root, argv[2]);
    }
    else throw std::runtime_error("use --large, --churn, --scan, --soak SECONDS [mixed] or --sample FLAT_FOLDER");
    check(scratch.cleanup(), "scratch cleanup");
    return 0;
  } catch (const fs::filesystem_error&) {
    std::cerr << "Filesystem error (private paths suppressed)\n";
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
  }
  return 1;
}
