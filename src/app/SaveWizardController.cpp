#include "app/SaveWizardController.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QStringList>

#include <chrono>
#include <thread>
#include <utility>

#include "app/AppController.h"
#include "core/Logger.h"
#include "core/PathUtils.h"
#include "core/ProcessLauncher.h"
#include "core/TimeUtils.h"

namespace cy {
namespace {

QString u8(const std::string& text) { return QString::fromStdString(text); }

// Adds a root once, comparing case-insensitively after normalizing separators.
void appendRoot(std::vector<std::string>* roots, QSet<QString>* seen,
                const QString& path) {
  const QString trimmed = path.trimmed();
  if (trimmed.isEmpty()) return;
  const QString key = QDir::cleanPath(trimmed).toLower();
  if (seen->contains(key)) return;
  seen->insert(key);
  roots->push_back(trimmed.toUtf8().toStdString());
}

}  // namespace

SaveWizardController::SaveWizardController(AppController* app, QObject* parent)
    : QObject(parent), app_(app) {}

SaveWizardController::~SaveWizardController() {
  // Background watchers hold a QPointer and will only release their job handle
  // when the game exits; they never kill the game.
  cancelled_.store(true);
  ++generation_;
}

QString SaveWizardController::state() const { return state_; }

QString SaveWizardController::gameId() const { return gameId_; }

QVariantList SaveWizardController::candidates() const { return candidates_; }

void SaveWizardController::setState(const QString& state) {
  if (state_ == state) return;
  state_ = state;
  emit stateChanged();
}

void SaveWizardController::fail(const QString& message) {
  setState(QStringLiteral("error"));
  emit failed(message);
}

SnapshotOptions SaveWizardController::buildOptions(
    const QVariantMap& details) const {
  SnapshotOptions options;
  options.maxDepth = 5;
  options.skipNames = {"temp",     "packages",   "microsoft",  "google",
                       "mozilla",  "code",       "npm",        "crashdumps",
                       "cache",    "gpucache",   "shadercache", "webcache"};

  std::vector<std::string> roots;
  QSet<QString> seen;

  const QString executable =
      details.value(QStringLiteral("executable")).toString();
  const QString workingDirectory =
      details.value(QStringLiteral("workingDirectory")).toString();
  if (!executable.isEmpty()) {
    appendRoot(&roots, &seen, QFileInfo(executable).absolutePath());
  }
  if (!workingDirectory.isEmpty()) {
    appendRoot(&roots, &seen, workingDirectory);
  }

  const path::KnownFolder knownFolders[] = {
      path::KnownFolder::Documents,      path::KnownFolder::SavedGames,
      path::KnownFolder::RoamingAppData, path::KnownFolder::LocalAppData,
      path::KnownFolder::ProgramData};
  for (const path::KnownFolder folder : knownFolders) {
    const Result<std::filesystem::path> resolved =
        path::knownFolderPath(folder);
    if (resolved.ok) {
      appendRoot(&roots, &seen, u8(path::toUtf8(resolved.value)));
    }
  }

  // LocalLow has no KNOWNFOLDERID; keep it explicitly under the profile.
  QString profile = qEnvironmentVariable("USERPROFILE");
  if (profile.isEmpty()) profile = QDir::homePath();
  if (!profile.isEmpty()) {
    appendRoot(&roots, &seen, QDir(profile).filePath("AppData/LocalLow"));
  }

  options.roots = std::move(roots);
  return options;
}

void SaveWizardController::start(const QString& gameId) {
  if (app_ == nullptr) {
    fail(QStringLiteral("内部错误：应用控制器不可用。"));
    return;
  }

  const QString trimmed = gameId.trimmed();
  const QVariantMap details =
      trimmed.isEmpty() ? QVariantMap() : app_->gameDetails(trimmed);
  if (details.isEmpty()) {
    gameId_.clear();
    if (!candidates_.isEmpty()) {
      candidates_.clear();
      emit candidatesChanged();
    }
    fail(QStringLiteral("找不到该游戏，无法定位存档。"));
    return;
  }

  // Invalidate any previous session. A launched game keeps running: its
  // watcher only releases the job handle when the process tree exits.
  cancelled_.store(true);
  ++generation_;
  const int generation = generation_;

  gameId_ = trimmed;
  gameName_ =
      details.value(QStringLiteral("name")).toString().toUtf8().toStdString();
  options_ = buildOptions(details);
  startFileTime_ = time::currentFileTime();
  snapshot_.reset();
  if (!candidates_.isEmpty()) {
    candidates_.clear();
    emit candidatesChanged();
  }
  cancelled_.store(false);
  setState(QStringLiteral("capturing"));

  QPointer<SaveWizardController> self(this);
  auto snapshot = std::make_shared<SaveSnapshot>();
  const SnapshotOptions options = options_;
  const uint64_t startFileTime = startFileTime_;

  std::thread([self, snapshot, options, startFileTime, generation]() {
    const auto scanStart = std::chrono::steady_clock::now();
    const VoidResult captured = snapshot->captureBefore(options, startFileTime);
    const long long elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - scanStart)
            .count();
    Logger::info("Save scan baseline: roots=" +
                 std::to_string(options.roots.size()) +
                 ", ms=" + std::to_string(elapsedMs));
    if (self.isNull()) return;
    QMetaObject::invokeMethod(
        self.data(),
        [self, snapshot, captured, generation]() {
          SaveWizardController* controller = self.data();
          if (controller == nullptr) return;
          if (generation != controller->generation_ ||
              controller->cancelled_.load()) {
            return;
          }
          if (!captured.ok) {
            controller->fail(QStringLiteral("扫描存档目录失败：%1")
                                 .arg(u8(captured.error)));
            return;
          }
          controller->snapshot_ = snapshot;
          controller->setState(QStringLiteral("ready"));
        },
        Qt::QueuedConnection);
  }).detach();
}

void SaveWizardController::beginFirstRun() {
  if (app_ == nullptr) {
    fail(QStringLiteral("内部错误：应用控制器不可用。"));
    return;
  }
  if (gameId_.isEmpty()) {
    fail(QStringLiteral("请先选择游戏。"));
    return;
  }
  // A repeated click while the watcher is already waiting must not launch a
  // second copy of the game.
  if (state_ == QStringLiteral("waiting")) return;

  const QVariantMap details = app_->gameDetails(gameId_);
  if (details.isEmpty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (details.value(QStringLiteral("running")).toBool()) {
    fail(QStringLiteral("该游戏正在运行，请先结束再启动。"));
    return;
  }
  // AppController only tracks launches it started itself, so the wizard keeps
  // its own session guard for a game it launched (including after cancel).
  if (wizardGameRunning_.load() ||
      (launchedPid_ != 0 && isProcessRunning(launchedPid_))) {
    fail(QStringLiteral("向导启动的游戏仍在运行，请先结束游戏再试。"));
    return;
  }
  launchedPid_ = 0;

  LaunchRequest request;
  request.executable = details.value(QStringLiteral("executable"))
                           .toString()
                           .toUtf8()
                           .toStdString();
  request.arguments = details.value(QStringLiteral("arguments"))
                          .toString()
                          .toUtf8()
                          .toStdString();
  request.workingDirectory = details.value(QStringLiteral("workingDirectory"))
                                 .toString()
                                 .toUtf8()
                                 .toStdString();
  if (request.executable.empty()) {
    fail(QStringLiteral("可执行文件路径为空，无法启动游戏。"));
    return;
  }

  Result<LaunchHandle> launched = launchProcess(request);
  if (!launched.ok) {
    fail(QStringLiteral("启动游戏失败：%1").arg(u8(launched.error)));
    return;
  }

  auto handle = std::make_shared<LaunchHandle>(std::move(launched.value));
  launchedPid_ = handle->pid;
  wizardGameRunning_.store(true);
  // AppController only tracks its own launchGame() calls. Mark the wizard
  // launch there too so cards, gameDetails and the launch/backup guards see
  // the game as running until the watcher below observes the tree exit.
  app_->setExternalGameRunning(gameId_, true);
  const QString runningGameId = gameId_;
  const int generation = generation_;
  setState(QStringLiteral("waiting"));

  QPointer<SaveWizardController> self(this);
  std::thread([self, handle, generation, runningGameId]() {
    const VoidResult waited =
        waitForProcessTree(handle->job, [] { return false; }, 250);
    if (!waited.ok) {
      qWarning() << "SaveWizard waitForProcessTree failed:" << u8(waited.error);
    }

    // The controller may have been destroyed while the game was running. Only
    // release the job handle in that case; it never kills the process.
    if (self.isNull()) {
      handle->close();
      return;
    }
    QMetaObject::invokeMethod(
        self.data(),
        [self, handle, generation, runningGameId]() {
          SaveWizardController* controller = self.data();
          if (controller == nullptr) {
            handle->close();
            return;
          }
          // Release the shared and wizard-owned running guards even when the
          // session was cancelled; the process tree has exited at this point.
          if (controller->app_ != nullptr) {
            controller->app_->setExternalGameRunning(runningGameId, false);
          }
          controller->wizardGameRunning_.store(false);
          if (controller->launchedPid_ == handle->pid) {
            controller->launchedPid_ = 0;
          }
          if (generation != controller->generation_ ||
              controller->cancelled_.load()) {
            handle->close();
            return;
          }
          // The game's process tree is gone: analyse what it wrote.
          controller->finishAndAnalyze();
          handle->close();
        },
        Qt::QueuedConnection);
  }).detach();
}

void SaveWizardController::finishAndAnalyze() {
  // Single-shot: the process watcher and the 我已完成 button can both try to
  // analyse. Only a session that is ready to launch or waiting for exit may
  // start it; a second call must not reset the user's checkbox selection.
  if (state_ != QStringLiteral("ready") &&
      state_ != QStringLiteral("waiting")) {
    Logger::info("Save scan finishAndAnalyze ignored in state " +
                 state_.toUtf8().toStdString());
    return;
  }
  if (snapshot_ == nullptr) {
    fail(QStringLiteral("存档扫描尚未准备好，请重新开始。"));
    return;
  }

  const auto snapshot = snapshot_;
  const SnapshotOptions options = options_;
  const uint64_t startFileTime = startFileTime_;
  const std::string gameName = gameName_;
  const int generation = generation_;
  setState(QStringLiteral("analyzing"));

  QPointer<SaveWizardController> self(this);
  std::thread([self, snapshot, options, startFileTime, gameName, generation]() {
    const auto scanStart = std::chrono::steady_clock::now();
    Result<std::vector<SaveCandidate>> found =
        snapshot->findCandidates(options, startFileTime, gameName);
    const long long elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - scanStart)
            .count();

    if (!found.ok) {
      Logger::warn("Save scan analysis failed: " + found.error);
      if (self.isNull()) return;
      QMetaObject::invokeMethod(
          self.data(),
          [self, found, generation]() {
            SaveWizardController* controller = self.data();
            if (controller == nullptr) return;
            if (generation != controller->generation_ ||
                controller->cancelled_.load()) {
              return;
            }
            controller->fail(QStringLiteral("分析存档位置失败：%1")
                                 .arg(u8(found.error)));
          },
          Qt::QueuedConnection);
      return;
    }

    // First-run semantics: only locations that actually changed during this
    // session are useful. Untouched save-named folders under the broad AppData
    // roots belong to other games/apps and must not be offered as this game's
    // save location (nor pre-selected).
    //
    // A session-modified directory also needs a relation signal to this game:
    // newly created, a save-like directory name, or the game name in its path.
    // Background apps (WebView/antivirus) modify their own .db files while the
    // measured game runs and would otherwise appear as "save locations".
    const std::size_t rawCount = found.value.size();
    const QString qtGameName = QString::fromStdString(gameName);
    // Match the core's byte-length rule: one CJK character (3 UTF-8 bytes) is
    // enough to be meaningful, a single ASCII letter is not.
    const bool checkGameName = qtGameName.toUtf8().size() >= 2;
    std::vector<SaveCandidate> sessionCandidates;
    sessionCandidates.reserve(rawCount);
    for (SaveCandidate& candidate : found.value) {
      if (!candidate.createdDuringSession && !candidate.modifiedDuringSession) {
        continue;
      }
      const bool gameNamed =
          checkGameName &&
          QString::fromStdString(candidate.path).contains(
              qtGameName, Qt::CaseInsensitive);
      const QString dirName =
          QString::fromStdString(candidate.dirName).toLower();
      const bool saveNamed =
          dirName.contains(QStringLiteral("save")) ||
          dirName.contains(QStringLiteral("存档")) ||
          dirName.contains(QStringLiteral("セーブ")) ||
          dirName.contains(QStringLiteral("profile")) ||
          dirName.contains(QStringLiteral("userdata"));
      if (!candidate.createdDuringSession && !gameNamed && !saveNamed) {
        continue;
      }
      sessionCandidates.push_back(std::move(candidate));
    }
    Logger::info("Save scan analysis: raw=" + std::to_string(rawCount) +
                 ", offered=" + std::to_string(sessionCandidates.size()) +
                 ", ms=" + std::to_string(elapsedMs));

    if (self.isNull()) return;
    QMetaObject::invokeMethod(
        self.data(),
        [self, sessionCandidates = std::move(sessionCandidates),
         generation]() {
          SaveWizardController* controller = self.data();
          if (controller == nullptr) return;
          if (generation != controller->generation_ ||
              controller->cancelled_.load()) {
            // A cancelled session must never publish candidates or set
            // "results", even though the core scan itself cannot be aborted.
            Logger::info("Save scan result ignored (cancelled or superseded)");
            return;
          }
          if (controller->state_ != QStringLiteral("analyzing")) {
            Logger::info("Save scan result ignored (state " +
                         controller->state_.toUtf8().toStdString() + ")");
            return;
          }
          controller->candidates_ = toVariantList(sessionCandidates);
          emit controller->candidatesChanged();
          controller->setState(QStringLiteral("results"));
        },
        Qt::QueuedConnection);
  }).detach();
}

void SaveWizardController::cancel() {
  cancelled_.store(true);
  ++generation_;

  const bool hadGame = !gameId_.isEmpty();
  gameId_.clear();
  snapshot_.reset();
  if (!candidates_.isEmpty()) {
    candidates_.clear();
    emit candidatesChanged();
  }
  if (state_ == QStringLiteral("idle")) {
    // gameId is part of the stateChanged notification; still inform bindings.
    if (hadGame) emit stateChanged();
  } else {
    setState(QStringLiteral("idle"));
  }
}

void SaveWizardController::saveSelection(const QVariantList& selectedPaths) {
  if (app_ == nullptr || gameId_.isEmpty()) {
    fail(QStringLiteral("请先选择游戏。"));
    return;
  }

  QStringList paths;
  QString primaryPath;
  for (const QVariant& value : selectedPaths) {
    QString path;
    bool primary = false;
    if (value.typeId() == QMetaType::QVariantMap) {
      const QVariantMap entry = value.toMap();
      path = entry.value(QStringLiteral("path")).toString().trimmed();
      primary = entry.value(QStringLiteral("primary")).toBool();
    } else {
      path = value.toString().trimmed();
    }
    if (path.isEmpty()) continue;
    if (!paths.contains(path)) paths.append(path);
    if (primary && primaryPath.isEmpty()) primaryPath = path;
  }

  if (paths.isEmpty()) {
    fail(QStringLiteral("请至少选择一个存档文件夹。"));
    return;
  }

  // The first entry is always the primary save location.
  if (!primaryPath.isEmpty()) {
    paths.removeAll(primaryPath);
    paths.prepend(primaryPath);
  }

  QVariantList requested;
  requested.reserve(static_cast<qsizetype>(paths.size()));
  for (const QString& path : paths) requested.append(path);

  app_->setSavePaths(gameId_, requested);

  // setSavePaths returns void and reports failures through App.errorOccurred;
  // confirm the persisted entry before declaring success.
  const QVariantMap details = app_->gameDetails(gameId_);
  const QVariantList saved =
      details.value(QStringLiteral("savePaths")).toList();
  bool persisted = saved.size() == paths.size();
  if (persisted) {
    for (qsizetype i = 0; i < paths.size(); ++i) {
      const QVariantMap entry = saved.at(i).toMap();
      if (entry.value(QStringLiteral("path")).toString() != paths.at(i)) {
        persisted = false;
        break;
      }
      if (entry.value(QStringLiteral("primary")).toBool() != (i == 0)) {
        persisted = false;
        break;
      }
    }
  }
  if (!persisted) {
    fail(QStringLiteral("保存存档路径失败，请重试。"));
    return;
  }

  // The selection is stored; stop any still-pending watcher/analysis callback
  // from replacing the saved state. A running game is left untouched and its
  // watcher thread still releases the job handle after it exits.
  cancelled_.store(true);
  ++generation_;
  setState(QStringLiteral("saved"));
  emit finished(gameId_);
}

QVariantList SaveWizardController::toVariantList(
    const std::vector<SaveCandidate>& candidates) {
  QVariantList list;
  list.reserve(static_cast<qsizetype>(candidates.size()));
  for (const SaveCandidate& candidate : candidates) {
    QVariantMap entry;
    // Candidate paths mix separators because the core builds them from a
    // filesystem::path; normalize for a stable library.json representation.
    entry.insert(QStringLiteral("path"), QDir::cleanPath(u8(candidate.path)));
    entry.insert(QStringLiteral("dirName"), u8(candidate.dirName));
    entry.insert(QStringLiteral("score"), candidate.score);
    entry.insert(QStringLiteral("fileCount"), candidate.fileCount);
    entry.insert(QStringLiteral("sizeBytes"),
                 QVariant::fromValue<qulonglong>(candidate.sizeBytes));
    entry.insert(QStringLiteral("createdDuringSession"),
                 candidate.createdDuringSession);
    entry.insert(QStringLiteral("modifiedDuringSession"),
                 candidate.modifiedDuringSession);

    QStringList evidence;
    evidence.reserve(static_cast<qsizetype>(candidate.evidence.size()));
    for (const std::string& item : candidate.evidence) {
      evidence.append(u8(item));
    }
    entry.insert(QStringLiteral("evidence"), evidence);

    QStringList sampleFiles;
    sampleFiles.reserve(static_cast<qsizetype>(candidate.sampleFiles.size()));
    for (const std::string& item : candidate.sampleFiles) {
      sampleFiles.append(u8(item));
    }
    entry.insert(QStringLiteral("sampleFiles"), sampleFiles);

    list.append(entry);
  }
  return list;
}

}  // namespace cy
