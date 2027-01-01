#include "app/SaveWizardController.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QtConcurrent/QtConcurrentRun>
#include <QSet>
#include <QStringList>

#include <chrono>
#include <utility>

#include "app/AppController.h"
#include "core/Logger.h"
#include "core/PathUtils.h"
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

SaveWizardController::SaveWizardController(AppController* app, QObject* parent,
                                           ScanScope scope)
    : QObject(parent), app_(app), scope_(scope) {
  if (app_) connect(app_, &AppController::gameRunningChanged, this,
                    [this](const QString& id, bool running) {
    if (!running && id == gameId_ && state_ == QStringLiteral("waiting"))
      finishAndAnalyze();
  });
}

SaveWizardController::~SaveWizardController() {
  scanStop_.request_stop();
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
  scanStop_.request_stop();
  ++generation_;
  snapshot_.reset();
  setState(QStringLiteral("error"));
  emit failed(message);
}

SnapshotOptions SaveWizardController::buildOptions(
    const QVariantMap& details) const {
  SnapshotOptions options;
  options.maxDepth = 5;
  // A restore for another game can run during a long wizard session. Its
  // staging files must not consume watch capacity or become candidates.
  options.excludedRoot = QDir(app_->dataDir()).filePath("backups").toStdString();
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

  // Isolated interaction tests must not traverse the user's profile.
  if (scope_ == ScanScope::GameFoldersOnly) {
    options.roots = std::move(roots);
    return options;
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
  scanStop_.request_stop();
  ++generation_;
  const int generation = generation_;

  gameId_ = trimmed;
  gameName_ =
      details.value(QStringLiteral("name")).toString().toUtf8().toStdString();
  scanStop_ = std::stop_source{};
  options_ = buildOptions(details);
  options_.stop = scanStop_.get_token();
  startFileTime_ = time::currentFileTime();
  snapshot_.reset();
  if (!candidates_.isEmpty()) {
    candidates_.clear();
    emit candidatesChanged();
  }
  setState(QStringLiteral("capturing"));

  auto snapshot = std::make_shared<SaveSnapshot>();
  const SnapshotOptions options = options_;
  const uint64_t startFileTime = startFileTime_;

  (void)QtConcurrent::run([snapshot, options, startFileTime]() {
    const auto scanStart = std::chrono::steady_clock::now();
    const VoidResult captured = snapshot->captureBefore(options, startFileTime);
    const long long elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - scanStart)
            .count();
    Logger::info("Save scan baseline: roots=" +
                 std::to_string(options.roots.size()) +
                 ", ms=" + std::to_string(elapsedMs));
    return captured;
  }).then(this, [this, snapshot, generation](const VoidResult& captured) {
    if (generation != generation_) return;
    if (!captured.ok) {
      fail(QStringLiteral("扫描存档目录失败：%1").arg(u8(captured.error)));
      return;
    }
    snapshot_ = snapshot;
    setState(QStringLiteral("ready"));
  });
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
  if (state_ != QStringLiteral("ready") || !snapshot_) return;

  const QVariantMap details = app_->gameDetails(gameId_);
  if (details.isEmpty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (details.value(QStringLiteral("running")).toBool()) {
    fail(QStringLiteral("该游戏正在运行，请先结束再启动。"));
    return;
  }
  // One owner for process tracking, statistics and exit backups, even
  // if the user dismisses the wizard while playing.
  const int generation = generation_;
  const QString id = gameId_;
  app_->launchGame(id);
  if (generation != generation_) return;
  if (!app_->gameDetails(gameId_).value(QStringLiteral("running")).toBool()) {
    fail(QStringLiteral("游戏未能启动，请检查路径或等待存档操作完成。"));
    return;
  }
  setState(QStringLiteral("waiting"));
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
  externalObservation_ = state_ == QStringLiteral("ready");
  setState(QStringLiteral("analyzing"));

  (void)QtConcurrent::run([snapshot, options, startFileTime, gameName]() {
    const auto scanStart = std::chrono::steady_clock::now();
    Result<std::vector<SaveCandidate>> found =
        snapshot->findCandidates(options, startFileTime, gameName);
    const long long elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - scanStart)
            .count();

    if (!found.ok) {
      if (!options.stop.stop_requested()) Logger::warn("Save scan analysis failed: " + found.error);
      return found;
    }

    // First-run semantics: only locations that actually changed during this
    // session are useful. Untouched save-named folders under the broad AppData
    // roots belong to other games/apps and must not be offered as this game's
    // save location (nor pre-selected).
    //
    // A session-modified directory also needs a relation signal to this game:
    // a save-like name, the game name in its path or a changed dedicated save.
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
      if (!candidate.createdDuringSession && !gameNamed && !saveNamed &&
          !candidate.changedSave) {
        continue;
      }
      sessionCandidates.push_back(std::move(candidate));
    }
    Logger::info("Save scan analysis: raw=" + std::to_string(rawCount) +
                 ", offered=" + std::to_string(sessionCandidates.size()) +
                 ", ms=" + std::to_string(elapsedMs));

    found.value = std::move(sessionCandidates);
    return found;
  }).then(this, [this, generation](const Result<std::vector<SaveCandidate>>& found) {
    if (generation != generation_ || state_ != QStringLiteral("analyzing")) return;
    if (!found.ok) {
      fail(QStringLiteral("分析存档位置失败：%1").arg(u8(found.error)));
      return;
    }
    snapshot_.reset();
    candidates_ = toVariantList(found.value);
    emit candidatesChanged();
    if (generation == generation_) setState(QStringLiteral("results"));
  });
}

void SaveWizardController::cancel() {
  scanStop_.request_stop();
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

void SaveWizardController::saveSelection(const QVariantList& selectedPaths,
                                         bool manual) {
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

  // An identical old value cannot prove this write succeeded. Leave the
  // selection intact so the user can retry after a pending backup finishes.
  if (!app_->setSavePaths(gameId_, requested)) {
    emit failed(QStringLiteral("存档路径未保存，请稍后重试。"));
    return;
  }

  // Record the visible ranks after persistence. Manual fallback never counts
  // as a candidate choice, even if the user picked the same directory.
  QStringList ranks;
  if (!manual && state_ == QStringLiteral("results")) {
    for (qsizetype i = 0; i < candidates_.size(); ++i) {
      if (paths.contains(candidates_.at(i).toMap().value("path").toString()))
        ranks.append(QString::number(i + 1));
    }
  }
  const auto source = ranks.empty() ? "manual" :
                      (externalObservation_ ? "external" : "launcher");
  Logger::info("Save selection: game=" + gameId_.toStdString() +
               " source=" + source + " offered=" + std::to_string(candidates_.size()) +
               " ranks=" + (ranks.empty() ? "-" : ranks.join(',').toStdString()));

  // The selection is stored; stop any still-pending watcher/analysis callback
  // from replacing the saved state. A running game is left untouched and its
  // watcher thread still releases the job handle after it exits.
  scanStop_.request_stop();
  ++generation_;
  snapshot_.reset();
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
