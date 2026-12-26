#include "app/AppController.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMetaObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtConcurrent/QtConcurrentRun>

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include "app/CoverService.h"
#include "app/GameListModel.h"
#include "core/ExeScanner.h"
#include "core/GameLibrary.h"
#include "core/Logger.h"
#include "core/PathUtils.h"
#include "core/ProcessLauncher.h"
#include "core/TimeUtils.h"
#include "core/Types.h"

namespace cy {
namespace {

// Sessions shorter than this are treated as accidental launches and are not
// added to the playtime counter.
constexpr qint64 kMinimumSessionSeconds = 10;

// Resolution order: explicit environment override, portable flag next to the
// executable, then the per-user roaming app data directory.
QString resolveDataDir() {
  const QString override = qEnvironmentVariable("CHANGYOU_DATA_DIR");
  if (!override.isEmpty()) return QDir(override).absolutePath();

  const QString appDir = QCoreApplication::applicationDirPath();
  if (QFileInfo::exists(QDir(appDir).filePath(QStringLiteral("portable.flag")))) {
    return QDir(appDir).filePath(QStringLiteral("data"));
  }

  QString base = qEnvironmentVariable("APPDATA");
  if (base.isEmpty()) base = QDir::homePath();
  return QDir(base).filePath(QStringLiteral("ChangYou"));
}

std::filesystem::path toFsPath(const QString& value) {
  return path::fromUtf8(value.toUtf8().toStdString());
}

QString u8(const std::string& text) { return QString::fromStdString(text); }

// ShellExecuteW passes the parameter string through almost verbatim, which is
// what explorer's /select switch needs: QProcess would re-quote the embedded
// quotes around a path containing spaces. Returns false when Windows rejects
// the request (ShellExecute reports values above 32 on success).
bool shellOpen(const std::wstring& file, const std::wstring& parameters) {
  const HINSTANCE result =
      ShellExecuteW(nullptr, L"open", file.c_str(),
                    parameters.empty() ? nullptr : parameters.c_str(), nullptr,
                    SW_SHOWNORMAL);
  return reinterpret_cast<std::intptr_t>(result) > 32;
}

// Core errors are English; map the duplicate case to a user-facing Chinese
// message and keep the technical detail for unexpected failures.
QString addGameError(const std::string& error) {
  const QString message = u8(error);
  if (message.contains(QStringLiteral("already added"))) {
    return QStringLiteral("该游戏已添加过（可执行文件重复）。");
  }
  return QStringLiteral("添加游戏失败：%1").arg(message);
}

bool readReducedMotionSetting() {
  // SPI_GETCLIENTAREAANIMATION is the Windows "Show animations in Windows"
  // switch. It also drives client-area animation preferences for apps.
  BOOL animationsEnabled = TRUE;
  if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled,
                             0)) {
    return false;
  }
  return animationsEnabled == FALSE;
}

// The scanner reports English reason strings; render them in the UI language.
// Unknown strings pass through so new core reasons stay visible.
QString reasonText(const std::string& reason) {
  const QString text = u8(reason);
  const QString patchPrefix =
      QStringLiteral("filename contains Chinese patch marker '");
  if (text.startsWith(patchPrefix)) {
    QString marker = text.mid(patchPrefix.size());
    marker.chop(1);  // Trailing quote.
    return QStringLiteral("文件名含汉化标记「%1」").arg(marker);
  }
  if (text == QStringLiteral("product name matches the folder name")) {
    return QStringLiteral("产品名与文件夹名匹配");
  }
  if (text == QStringLiteral("very large executable (at least 100 MB)")) {
    return QStringLiteral("可执行文件很大（至少 100 MB）");
  }
  if (text == QStringLiteral("large executable (at least 20 MB)")) {
    return QStringLiteral("可执行文件较大（至少 20 MB）");
  }
  if (text == QStringLiteral("sizeable executable (at least 5 MB)")) {
    return QStringLiteral("可执行文件大小正常（至少 5 MB）");
  }
  if (text == QStringLiteral("sizeable executable (at least 1 MB)")) {
    return QStringLiteral("可执行文件大小正常（至少 1 MB）");
  }
  if (text == QStringLiteral("executable over 256 KB")) {
    return QStringLiteral("可执行文件超过 256 KB");
  }
  if (text == QStringLiteral("executable over 64 KB")) {
    return QStringLiteral("可执行文件超过 64 KB");
  }
  if (text == QStringLiteral("has file content")) {
    return QStringLiteral("文件非空");
  }
  if (text == QStringLiteral("name contains 'launcher' (downgraded)")) {
    return QStringLiteral("文件名含 launcher，已降权");
  }
  if (text == QStringLiteral("located at the folder root")) {
    return QStringLiteral("位于游戏文件夹根目录");
  }
  if (text == QStringLiteral("one folder below the root")) {
    return QStringLiteral("位于根目录下一级");
  }
  if (text == QStringLiteral("shallow path (depth 2)")) {
    return QStringLiteral("路径较浅（第 2 层）");
  }
  if (text == QStringLiteral("recently modified")) {
    return QStringLiteral("最近修改过");
  }
  if (text == QStringLiteral("modified in the last 30 days")) {
    return QStringLiteral("30 天内修改过");
  }
  if (text == QStringLiteral("modified in the last year")) {
    return QStringLiteral("一年内修改过");
  }
  return text;
}

}  // namespace

AppController::AppController(QObject* parent)
    : QObject(parent),
      dataDir_(resolveDataDir()),
      cover_(std::make_unique<CoverService>(toFsPath(dataDir_))),
      model_(std::make_unique<GameListModel>(dataDir_)),
      reducedMotion_(readReducedMotionSetting()) {}

AppController::~AppController() { persistSettings(); }

VoidResult AppController::initialize() {
  const std::filesystem::path dataDir = toFsPath(dataDir_);
  Logger::init(dataDir / "logs" / "app.log");

  settings_ = std::make_unique<SettingsStore>(dataDir);
  settingsValues_ = settings_->load();
  Logger::info(
      "Loaded settings: sort=" + settingsValues_.sortMode +
      ", backupRetention=" + std::to_string(settingsValues_.backupRetention) +
      ", window=" +
      (settingsValues_.hasWindowGeometry
           ? std::to_string(settingsValues_.windowX) + "," +
                 std::to_string(settingsValues_.windowY) + " " +
                 std::to_string(settingsValues_.windowWidth) + "x" +
                 std::to_string(settingsValues_.windowHeight)
           : std::string("default")));

  library_ = std::make_unique<GameLibrary>(dataDir);
  const VoidResult loaded = library_->load();
  if (!loaded.ok) {
    qWarning() << "Failed to load game library:" << u8(loaded.error);
    Logger::warn("Failed to load game library: " + loaded.error);
    // Leave the model untouched. On startup it is empty; on a failed reload
    // the previously loaded rows must stay in sync with library_->games().
    emit countsChanged();
    return loaded;
  }

  model_->setGames(library_->games());
  // Apply the persisted sort before QML binds to App.sortMode.
  model_->setSortMode(u8(settingsValues_.sortMode));
  emit countsChanged();
  Logger::info("Loaded " + std::to_string(library_->games().size()) +
               " game(s) from " + dataDir_.toUtf8().toStdString());
  return VoidResult::success();
}

void AppController::persistSettings() {
  if (!settings_) return;
  const VoidResult saved = settings_->save(settingsValues_);
  if (!saved.ok) {
    qWarning() << "Saving settings.json failed:" << u8(saved.error);
    Logger::warn("Saving settings.json failed: " + saved.error);
  }
}

QVariantMap AppController::windowGeometry() const {
  QVariantMap geometry;
  if (!settingsValues_.hasWindowGeometry) return geometry;
  geometry.insert(QStringLiteral("x"), settingsValues_.windowX);
  geometry.insert(QStringLiteral("y"), settingsValues_.windowY);
  geometry.insert(QStringLiteral("width"), settingsValues_.windowWidth);
  geometry.insert(QStringLiteral("height"), settingsValues_.windowHeight);
  return geometry;
}

int AppController::backupRetention() const {
  return settingsValues_.backupRetention;
}

bool AppController::blueAccent() const { return settingsValues_.blueAccent; }

void AppController::saveWindowGeometry(int x, int y, int width, int height) {
  if (width <= 0 || height <= 0) return;
  settingsValues_.hasWindowGeometry = true;
  settingsValues_.windowX = x;
  settingsValues_.windowY = y;
  settingsValues_.windowWidth = width;
  settingsValues_.windowHeight = height;
  persistSettings();
}

void AppController::setBackupRetention(int retention) {
  if (retention != 0 && retention != 5 && retention != 10 &&
      retention != 20) {
    retention = 10;
  }
  if (settingsValues_.backupRetention == retention) return;
  settingsValues_.backupRetention = retention;
  emit backupRetentionChanged();
  persistSettings();
}

void AppController::setBlueAccent(bool enabled) {
  if (settingsValues_.blueAccent == enabled) return;
  settingsValues_.blueAccent = enabled;
  emit blueAccentChanged();
  persistSettings();
}

GameListModel* AppController::gameModel() { return model_.get(); }

QString AppController::dataDir() const { return dataDir_; }

QString AppController::heroGameId() const {
  return u8(hero_.currentId());
}

QString AppController::pinnedGameId() const {
  return u8(hero_.pinnedId());
}

void AppController::previewGame(const QString& id) {
  if (id.isEmpty()) {
    leaveLibrary();
    return;
  }
  hero_.hover(id.toUtf8().toStdString());
  emit heroChanged();
}

void AppController::pinGame(const QString& id) {
  if (id.isEmpty()) return;
  hero_.click(id.toUtf8().toStdString());
  emit heroChanged();
}

void AppController::clearPin() {
  hero_.clear();
  emit heroChanged();
}

void AppController::leaveLibrary() {
  hero_.leave();
  emit heroChanged();
}

QString AppController::viewMode() const {
  return model_ != nullptr ? model_->viewMode() : QStringLiteral("all");
}

QString AppController::sortMode() const {
  return model_ != nullptr ? model_->sortMode() : QStringLiteral("added");
}

QString AppController::searchText() const {
  return model_ != nullptr ? model_->searchText() : QString();
}

int AppController::totalGameCount() const {
  return library_ ? static_cast<int>(library_->games().size()) : 0;
}

int AppController::favoriteCount() const {
  if (!library_) return 0;
  int count = 0;
  for (const Game& game : library_->games()) {
    if (game.favorite) ++count;
  }
  return count;
}

int AppController::runningGameCount() const {
  return model_ != nullptr ? model_->runningCount() : 0;
}

bool AppController::reducedMotion() const { return reducedMotion_; }

bool AppController::scanInProgress() const { return scanInProgress_; }

void AppController::refreshReducedMotion() {
  const bool current = readReducedMotionSetting();
  if (current == reducedMotion_) return;
  reducedMotion_ = current;
  emit reducedMotionChanged();
}

QVariantMap AppController::gameDetails(const QString& id) const {
  if (!library_) return {};

  const Game* game = library_->find(id.toUtf8().toStdString());
  if (!game) return {};

  QVariantList savePaths;
  savePaths.reserve(static_cast<qsizetype>(game->savePaths.size()));
  for (const SavePath& savePath : game->savePaths) {
    QVariantMap entry;
    entry.insert(QStringLiteral("path"), u8(savePath.path));
    entry.insert(QStringLiteral("label"), u8(savePath.label));
    entry.insert(QStringLiteral("primary"), savePath.primary);
    savePaths.append(entry);
  }

  QVariantMap details;
  details.insert(QStringLiteral("id"), u8(game->id));
  details.insert(QStringLiteral("name"), u8(game->name));
  details.insert(QStringLiteral("executable"), u8(game->executable));
  details.insert(QStringLiteral("arguments"), u8(game->arguments));
  details.insert(QStringLiteral("workingDirectory"), u8(game->workingDirectory));
  // JSON-named relative paths for downstream consumers; URLs are added below
  // for QML convenience.
  details.insert(QStringLiteral("coverPath"), u8(game->coverPath));
  details.insert(QStringLiteral("heroPath"), u8(game->heroPath));
  details.insert(QStringLiteral("coverUrl"),
                 game->coverPath.empty()
                     ? QVariant(QString())
                     : QVariant(QUrl::fromLocalFile(
                           QDir(dataDir_).filePath(u8(game->coverPath)))));
  details.insert(QStringLiteral("heroUrl"),
                 game->heroPath.empty()
                     ? QVariant(QString())
                     : QVariant(QUrl::fromLocalFile(
                           QDir(dataDir_).filePath(u8(game->heroPath)))));
  // Pixel dimensions let QML distinguish a real wide hero from a low-res
  // 16:9 derivative of a 3:4/icon cover. Without this, a 32x32 exe icon
  // silently wins the full-bleed branch and looks blurry.
  const auto imageDimensions = [&](const char* widthKey, const char* heightKey,
                                   const std::string& relativePath) {
    int width = 0;
    int height = 0;
    if (!relativePath.empty()) {
      QImageReader reader(QDir(dataDir_).filePath(u8(relativePath)));
      const QSize size = reader.size();
      if (size.isValid()) {
        width = size.width();
        height = size.height();
      }
    }
    details.insert(QString::fromLatin1(widthKey), width);
    details.insert(QString::fromLatin1(heightKey), height);
  };
  imageDimensions("coverWidth", "coverHeight", game->coverPath);
  imageDimensions("heroWidth", "heroHeight", game->heroPath);
  details.insert(QStringLiteral("savePaths"), savePaths);
  details.insert(QStringLiteral("favorite"), game->favorite);
  details.insert(QStringLiteral("playtimeSeconds"),
                 QVariant::fromValue<qlonglong>(game->playtimeSeconds));
  details.insert(QStringLiteral("lastPlayedAt"), u8(game->lastPlayedAt));
  details.insert(QStringLiteral("addedAt"), u8(game->addedAt));
  details.insert(QStringLiteral("launchCount"), game->launchCount);
  details.insert(QStringLiteral("notes"), u8(game->notes));
  details.insert(QStringLiteral("launchNote"), u8(game->launchNote));
  details.insert(QStringLiteral("missing"), game->missing);
  details.insert(QStringLiteral("running"),
                 model_ != nullptr && model_->isRunning(id));
  return details;
}

Game AppController::gameCopy(const QString& id) const {
  if (!library_ || id.isEmpty()) return {};
  const Game* game = library_->find(id.toUtf8().toStdString());
  return game != nullptr ? *game : Game{};
}

void AppController::saveGame(const QVariantMap& data) {
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const QString id = data.value(QStringLiteral("id")).toString();
  if (saveLocks_.contains(id)) {
    emit errorOccurred(QStringLiteral("正在处理此游戏的存档，请稍后再试。"));
    return;
  }
  const Game* stored = library_->find(id.toUtf8().toStdString());
  if (stored == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }

  const QString name = data.value(QStringLiteral("name")).toString().trimmed();
  if (name.isEmpty()) {
    emit errorOccurred(QStringLiteral("请填写游戏名称。"));
    return;
  }

  const QString executable =
      data.value(QStringLiteral("executable")).toString().trimmed();
  if (executable.isEmpty()) {
    emit errorOccurred(QStringLiteral("请填写可执行文件路径。"));
    return;
  }

  // Start from the stored entry so counters and timestamps survive edits.
  Game game = *stored;
  const std::string executableUtf8 = executable.toUtf8().toStdString();
  const bool executableChanged = game.executable != executableUtf8;

  game.name = name.toUtf8().toStdString();
  game.executable = executableUtf8;
  game.arguments =
      data.value(QStringLiteral("arguments")).toString().toUtf8().toStdString();
  QString workingDirectory =
      data.value(QStringLiteral("workingDirectory")).toString().trimmed();
  if (workingDirectory.isEmpty()) {
    workingDirectory = QFileInfo(executable).absolutePath();
  }
  game.workingDirectory = workingDirectory.toUtf8().toStdString();
  game.favorite = data.value(QStringLiteral("favorite")).toBool();
  game.notes =
      data.value(QStringLiteral("notes")).toString().toUtf8().toStdString();

  const QString oldCover = u8(game.coverPath);
  const QString newCover =
      data.value(QStringLiteral("coverPath")).toString().trimmed();
  game.coverPath = newCover.toUtf8().toStdString();

  std::vector<SavePath> savePaths;
  bool primarySeen = false;
  const QVariantList rawSavePaths =
      data.value(QStringLiteral("savePaths")).toList();
  savePaths.reserve(static_cast<std::size_t>(rawSavePaths.size()));
  for (const QVariant& value : rawSavePaths) {
    const QVariantMap entry = value.toMap();
    SavePath savePath;
    savePath.path = entry.value(QStringLiteral("path"))
                        .toString()
                        .trimmed()
                        .toUtf8()
                        .toStdString();
    if (savePath.path.empty()) continue;
    savePath.label = entry.value(QStringLiteral("label"))
                         .toString()
                         .trimmed()
                         .toUtf8()
                         .toStdString();
    if (savePath.label.empty()) savePath.label = "其他";
    if (!primarySeen && entry.value(QStringLiteral("primary")).toBool()) {
      savePath.primary = true;
      primarySeen = true;
    }
    savePaths.push_back(std::move(savePath));
  }
  // Exactly one primary entry when paths exist.
  if (!savePaths.empty() && !primarySeen) savePaths.front().primary = true;
  game.savePaths = std::move(savePaths);

  if (executableChanged) {
    game.missing = !QFileInfo(executable).isFile();
    if (!game.missing) game.launchNote.clear();
  }

  // The hero is derived from the cover; regenerate it only when the cover
  // itself changed so saving an unrelated field stays fast.
  if (newCover != oldCover) {
    if (newCover.isEmpty()) {
      game.heroPath.clear();
    } else {
      const Result<std::string> hero =
          cover_->generateHero(newCover.toUtf8().toStdString());
      if (hero.ok) {
        game.heroPath = hero.value;
      } else {
        qWarning() << "Hero generation failed:" << u8(hero.error);
        Logger::warn("Hero generation failed: " + hero.error);
      }
    }
  }

  const VoidResult updated = library_->updateGame(game);
  if (!updated.ok) {
    qWarning() << "Saving game properties failed:" << u8(updated.error);
    Logger::warn("Saving game properties failed: " + updated.error);
    emit errorOccurred(
        QStringLiteral("保存修改失败：%1").arg(u8(updated.error)));
    return;
  }

  model_->refreshGame(game);
  emit heroChanged();
  emit libraryChanged();
  emit countsChanged();
  Logger::info("Updated game " + game.id);
}

void AppController::removeGame(const QString& id) {
  if (saveLocks_.contains(id)) {
    emit errorOccurred(QStringLiteral("正在处理此游戏的存档，请稍后再试。"));
    return;
  }
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const std::string gameId = id.toUtf8().toStdString();
  if (library_->find(gameId) == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }
  // Reject both launch paths: activeLaunches_ covers normal launches and the
  // model's running set covers games started by the save wizard.
  if (activeLaunches_.contains(id) ||
      (model_ != nullptr && model_->isRunning(id))) {
    emit errorOccurred(QStringLiteral("该游戏正在运行中，请先结束游戏。"));
    return;
  }

  // Entry-only removal: no file under the game directory is touched.
  const VoidResult removed = library_->removeGame(gameId);
  if (!removed.ok) {
    qWarning() << "Removing game failed:" << u8(removed.error);
    Logger::warn("Removing game failed: " + removed.error);
    emit errorOccurred(
        QStringLiteral("从库中移除失败：%1").arg(u8(removed.error)));
    return;
  }

  model_->setGames(library_->games());
  if (hero_.pinnedId() == gameId) {
    hero_.clear();
    emit heroChanged();
  } else if (hero_.currentId() == gameId) {
    hero_.leave();
    emit heroChanged();
  }
  emit gameRemoved(id);
  emit libraryChanged();
  emit countsChanged();
  emit runningGameCountChanged();
  Logger::info("Removed game " + gameId + " from the library");
}

void AppController::setFavorite(const QString& id, bool favorite) {
  if (!library_) return;

  const Game* stored = library_->find(id.toUtf8().toStdString());
  if (stored == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (stored->favorite == favorite) return;

  Game game = *stored;
  game.favorite = favorite;
  const VoidResult updated = library_->updateGame(game);
  if (!updated.ok) {
    qWarning() << "Saving favorite state failed:" << u8(updated.error);
    Logger::warn("Saving favorite state failed: " + updated.error);
    emit errorOccurred(
        QStringLiteral("保存收藏状态失败：%1").arg(u8(updated.error)));
    return;
  }

  model_->refreshGame(game);
  emit heroChanged();
  emit libraryChanged();
  emit countsChanged();
}

void AppController::setViewMode(const QString& mode) {
  if (!model_) return;
  const QString previousSort = model_->sortMode();
  model_->setViewMode(mode);
  emit viewModeChanged();
  if (model_->sortMode() != previousSort) {
    // Entering the recent view may select the recent sort; persist it too.
    settingsValues_.sortMode = model_->sortMode().toUtf8().toStdString();
    persistSettings();
    emit sortModeChanged();
  }
}

void AppController::setSearchText(const QString& text) {
  if (!model_ || model_->searchText() == text) return;
  model_->setSearchText(text);
  emit searchTextChanged();
}

void AppController::setSortMode(const QString& mode) {
  if (!model_) return;
  const QString previous = model_->sortMode();
  model_->setSortMode(mode);
  if (model_->sortMode() != previous) {
    settingsValues_.sortMode = model_->sortMode().toUtf8().toStdString();
    persistSettings();
    emit sortModeChanged();
  }
}

void AppController::setSavePaths(const QString& id, const QVariantList& paths) {
  if (saveLocks_.contains(id)) {
    emit errorOccurred(QStringLiteral("正在处理此游戏的存档，请稍后再试。"));
    return;
  }
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const std::string gameId = id.toUtf8().toStdString();
  const Game* stored = library_->find(gameId);
  if (stored == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }

  std::vector<SavePath> savePaths;
  savePaths.reserve(static_cast<std::size_t>(paths.size()));
  bool primarySeen = false;
  for (const QVariant& value : paths) {
    QString path;
    QString label;
    if (value.typeId() == QMetaType::QVariantMap) {
      const QVariantMap entry = value.toMap();
      path = entry.value(QStringLiteral("path")).toString().trimmed();
      label = entry.value(QStringLiteral("label")).toString().trimmed();
    } else {
      path = value.toString().trimmed();
    }
    if (path.isEmpty()) continue;

    SavePath savePath;
    savePath.path = path.toUtf8().toStdString();
    if (label.isEmpty()) {
      label = savePaths.empty()
                  ? QStringLiteral("主存档")
                  : QStringLiteral("存档 %1").arg(savePaths.size() + 1);
    }
    savePath.label = label.toUtf8().toStdString();
    // Order defines the primary entry: the first non-empty path wins.
    if (!primarySeen) {
      savePath.primary = true;
      primarySeen = true;
    }
    savePaths.push_back(std::move(savePath));
  }

  if (savePaths.empty()) {
    emit errorOccurred(QStringLiteral("请至少选择一个存档文件夹。"));
    return;
  }

  Game game = *stored;
  game.savePaths = std::move(savePaths);
  const VoidResult updated = library_->updateGame(game);
  if (!updated.ok) {
    qWarning() << "Saving save paths failed:" << u8(updated.error);
    Logger::warn("Saving save paths failed: " + updated.error);
    emit errorOccurred(
        QStringLiteral("保存存档路径失败：%1").arg(u8(updated.error)));
    return;
  }

  model_->refreshGame(game);
  emit heroChanged();
  emit libraryChanged();
  Logger::info("Updated save paths for " + game.id);
}

void AppController::openGameFolder(const QString& id) {
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const Game* game = library_->find(id.toUtf8().toStdString());
  if (game == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }

  const QString executable = u8(game->executable);
  if (executable.isEmpty() || !QFileInfo(executable).isFile()) {
    Logger::warn("Open game folder blocked for " + game->id +
                 ": executable missing: " + game->executable);
    emit errorOccurred(
        QStringLiteral("可执行文件不存在：%1").arg(executable));
    return;
  }

  // Keep the selection on the executable; Windows filenames cannot contain a
  // double quote, so wrapping the native path in quotes is safe here.
  const QString nativePath = QDir::toNativeSeparators(executable);
  const std::wstring parameters =
      L"/select,\"" + nativePath.toStdWString() + L"\"";
  if (!shellOpen(L"explorer.exe", parameters)) {
    Logger::warn("Failed to open Explorer at " + game->executable);
    emit errorOccurred(
        QStringLiteral("无法打开游戏所在文件夹：%1").arg(nativePath));
    return;
  }
  Logger::info("Opened game folder for " + game->id);
}

void AppController::openSaveFolder(const QString& id, const QString& path) {
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const Game* game = library_->find(id.toUtf8().toStdString());
  if (game == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }

  QString selected = QDir::fromNativeSeparators(path.trimmed());
  if (selected.isEmpty()) {
    // No explicit entry: prefer the primary save location, otherwise the first
    // one. Empty means the wizard has not located a folder yet.
    const SavePath* primary = nullptr;
    for (const SavePath& candidate : game->savePaths) {
      if (candidate.primary) {
        primary = &candidate;
        break;
      }
    }
    if (primary == nullptr && !game->savePaths.empty()) {
      primary = &game->savePaths.front();
    }
    if (primary == nullptr) {
      emit savePathMissing(id, QString());
      return;
    }
    selected = u8(primary->path);
  }

  if (selected.isEmpty()) {
    emit savePathMissing(id, QString());
    return;
  }

  const QFileInfo info(selected);
  if (!info.exists() || !info.isDir()) {
    Logger::warn("Save folder missing for " + game->id + ": " +
                 selected.toUtf8().toStdString());
    emit savePathMissing(id, selected);
    return;
  }

  const QString nativePath = QDir::toNativeSeparators(selected);
  if (!shellOpen(nativePath.toStdWString(), {})) {
    Logger::warn("Failed to open save folder for " + game->id + ": " +
                 selected.toUtf8().toStdString());
    emit errorOccurred(
        QStringLiteral("无法打开存档文件夹：%1").arg(nativePath));
    return;
  }
  Logger::info("Opened save folder for " + game->id);
}

void AppController::reloadLibrary() {
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const VoidResult loaded = library_->load();
  if (!loaded.ok) {
    qWarning() << "Reloading game library failed:" << u8(loaded.error);
    Logger::warn("Reloading game library failed: " + loaded.error);
    emit errorOccurred(
        QStringLiteral("刷新游戏库失败：%1").arg(u8(loaded.error)));
    return;
  }

  model_->setGames(library_->games());

  // Drop hero state that refers to a game removed outside the application.
  const std::string current = hero_.currentId();
  const std::string pinned = hero_.pinnedId();
  const bool currentGone =
      !current.empty() && library_->find(current) == nullptr;
  const bool pinnedGone = !pinned.empty() && library_->find(pinned) == nullptr;
  if (currentGone || pinnedGone) {
    hero_.clear();
    emit heroChanged();
  }

  emit libraryChanged();
  emit countsChanged();
  emit runningGameCountChanged();
  Logger::info("Reloaded " + std::to_string(library_->games().size()) +
               " game(s) from disk");
}

QString AppController::logPath() const {
  return QDir(dataDir_).filePath(QStringLiteral("logs/app.log"));
}

void AppController::openLogFolder() const {
  const QFileInfo file(logPath());
  const QString folder = file.absolutePath();
  if (file.exists()) {
    const QString native = QDir::toNativeSeparators(file.absoluteFilePath());
    if (shellOpen(L"explorer.exe",
                  L"/select,\"" + native.toStdWString() + L"\"")) {
      return;
    }
  }
  // No log yet (or /select failed): open the logs folder itself.
  shellOpen(QDir::toNativeSeparators(folder).toStdWString(), {});
}

QString AppController::appVersion() const { return QStringLiteral("0.1.0"); }

void AppController::scanFolder(const QUrl& folder) {
  QString target = folder.toLocalFile();
  if (target.isEmpty()) {
    emit errorOccurred(QStringLiteral("请选择游戏文件夹或可执行文件。"));
    return;
  }

  const QFileInfo info(target);
  if (info.isFile()) target = info.absolutePath();
  if (target.isEmpty()) {
    emit errorOccurred(QStringLiteral("无法解析所选文件夹路径。"));
    return;
  }

  // A valid new scan supersedes an in-flight one. Bump the generation
  // silently (no scanCancelled signal) so the old worker's result is dropped;
  // the new scan immediately sets scanInProgress_ true again below.
  if (scanInProgress_) {
    ++scanGeneration_;
    scanInProgress_ = false;
  }

  const std::string targetUtf8 = target.toUtf8().toStdString();
  const quint64 generation = ++scanGeneration_;
  scanInProgress_ = true;
  emit scanInProgressChanged();
  emit scanStarted();

  QPointer<AppController> self(this);
  // Only the filesystem walk runs off-thread. Icon extraction and QVariant
  // construction stay on the main thread with the rest of the QML surface.
  (void)QtConcurrent::run([self, targetUtf8, generation, target]() {
    Result<std::vector<ExeCandidate>> scanned = cy::scanFolder(targetUtf8);
    if (self.isNull()) return;
    QMetaObject::invokeMethod(
        self.data(),
        [self, generation, target, scanned = std::move(scanned)]() mutable {
          AppController* controller = self.data();
          if (controller == nullptr) return;
          if (generation != controller->scanGeneration_ ||
              !controller->scanInProgress_) {
            // Cancelled or superseded: do not touch the UI or candidates.
            return;
          }
          controller->scanInProgress_ = false;
          emit controller->scanInProgressChanged();

          if (!scanned.ok) {
            emit controller->errorOccurred(
                QStringLiteral("扫描游戏文件夹失败：%1")
                    .arg(u8(scanned.error)));
            return;
          }

          QVariantList candidates;
          candidates.reserve(static_cast<qsizetype>(scanned.value.size()));
          for (const ExeCandidate& candidate : scanned.value) {
            const QString path = u8(candidate.path);
            QVariantMap entry;
            entry.insert(QStringLiteral("path"), path);
            entry.insert(QStringLiteral("fileName"), u8(candidate.fileName));
            entry.insert(QStringLiteral("sizeBytes"),
                         QVariant::fromValue<qulonglong>(candidate.sizeBytes));
            entry.insert(QStringLiteral("productName"),
                         u8(candidate.productName));
            entry.insert(QStringLiteral("score"), candidate.score);

            QStringList reasons;
            reasons.reserve(static_cast<qsizetype>(candidate.reasons.size()));
            for (const std::string& reason : candidate.reasons) {
              reasons.append(reasonText(reason));
            }
            entry.insert(QStringLiteral("reasons"), reasons);
            // Pre-joined form because list roles are awkward to render from a
            // QML ListModel delegate.
            entry.insert(QStringLiteral("reasonsText"),
                         reasons.join(QStringLiteral("；")));

            // Small base64 PNG for the candidate row; empty when the exe has
            // no icon.
            const Result<std::string> icon =
                controller->cover_->exeIconDataUrl(candidate.path);
            entry.insert(QStringLiteral("iconUrl"),
                         icon.ok ? u8(icon.value) : QString());

            // Convenience values for the QML dialog; the plain path stays the
            // source of truth for display and persistence.
            entry.insert(QStringLiteral("url"), QUrl::fromLocalFile(path));
            entry.insert(QStringLiteral("workingDirectory"),
                         QFileInfo(path).absolutePath());
            candidates.append(entry);
          }

          Logger::info("Scanned " + target.toUtf8().toStdString() + ": " +
                       std::to_string(candidates.size()) + " candidate(s)");
          emit controller->scanCompleted(candidates);
        },
        Qt::QueuedConnection);
  });
}

void AppController::cancelScan() {
  if (!scanInProgress_) return;
  // Invalidating the generation makes the worker's eventual result a no-op;
  // it cannot stop a filesystem walk already in progress.
  ++scanGeneration_;
  scanInProgress_ = false;
  emit scanInProgressChanged();
  emit scanCancelled();
}

void AppController::addGame(const QString& name, const QUrl& exe,
                            const QString& arguments,
                            const QUrl& workingDirectory,
                            const QString& coverPath) {
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const QString trimmedName = name.trimmed();
  if (trimmedName.isEmpty()) {
    emit errorOccurred(QStringLiteral("请填写游戏名称。"));
    return;
  }

  const QString exePath = exe.toLocalFile();
  const QFileInfo exeInfo(exePath);
  if (exePath.isEmpty() || !exeInfo.isFile()) {
    emit errorOccurred(QStringLiteral("可执行文件不存在：%1").arg(exePath));
    return;
  }

  QString workingDir = workingDirectory.toLocalFile();
  if (workingDir.isEmpty()) workingDir = exeInfo.absolutePath();

  NewGame request;
  request.name = trimmedName.toUtf8().toStdString();
  request.executable = exePath.toUtf8().toStdString();
  request.arguments = arguments.toUtf8().toStdString();
  request.workingDirectory = workingDir.toUtf8().toStdString();

  Result<Game> added = library_->addGame(request);
  if (!added.ok) {
    const QString message = addGameError(added.error);
    Logger::warn("Failed to add game: " + added.error);
    emit errorOccurred(message);
    return;
  }

  Game game = std::move(added.value);

  // A cover imported through importCover() wins; otherwise fall back to the
  // executable's embedded icon (or no cover at all).
  const QString customCover = coverPath.trimmed();
  const bool hasCustomCover =
      !customCover.isEmpty() &&
      QFileInfo::exists(QDir(dataDir_).filePath(customCover));
  const Result<std::string> cover =
      hasCustomCover
          ? Result<std::string>::success(customCover.toUtf8().toStdString())
          : cover_->importCoverFromExe(request.executable);
  if (cover.ok) {
    game.coverPath = cover.value;
    const Result<std::string> hero = cover_->generateHero(cover.value);
    if (hero.ok) {
      game.heroPath = hero.value;
    } else {
      qWarning() << "Hero generation failed:" << u8(hero.error);
      Logger::warn("Hero generation failed: " + hero.error);
    }

    const VoidResult updated = library_->updateGame(game);
    if (!updated.ok) {
      qWarning() << "Saving cover paths failed:" << u8(updated.error);
      Logger::warn("Saving cover paths failed: " + updated.error);
    }
  } else {
    Logger::info("No cover icon for " + request.executable + ": " +
                 cover.error);
  }

  model_->refreshGame(game);
  emit countsChanged();
  Logger::info("Added game " + game.id + " (" + game.name + ")");
  emit gameAdded(u8(game.id));
}

QUrl AppController::toFileUrl(const QString& path) const {
  const QString trimmed = path.trimmed();
  if (trimmed.isEmpty()) return {};
  return QUrl::fromLocalFile(QDir::fromNativeSeparators(trimmed));
}

QString AppController::importCover(const QUrl& imageUrl) {
  const QString imagePath = imageUrl.toLocalFile();
  if (imagePath.isEmpty()) {
    emit errorOccurred(QStringLiteral("请选择封面图片文件。"));
    return {};
  }

  const Result<std::string> imported =
      cover_->importCoverFromFile(imagePath.toUtf8().toStdString());
  if (!imported.ok) {
    emit errorOccurred(
        QStringLiteral("封面导入失败：%1").arg(u8(imported.error)));
    return {};
  }
  return u8(imported.value);
}

QUrl AppController::fileUrl(const QString& relativePath) const {
  if (relativePath.isEmpty()) return {};
  return QUrl::fromLocalFile(QDir(dataDir_).filePath(relativePath));
}

void AppController::setAutoBackup(bool enabled) {
  if (settingsValues_.autoBackup == enabled) return;
  settingsValues_.autoBackup = enabled;
  persistSettings();
  emit autoBackupChanged();
}

void AppController::launchGame(const QString& id) {
  if (saveLocks_.contains(id)) {
    emit errorOccurred(QStringLiteral("正在处理此游戏的存档，请稍后再试。"));
    return;
  }
  if (!library_) {
    emit errorOccurred(QStringLiteral("游戏库尚未初始化，请重启应用。"));
    return;
  }

  const std::string gameId = id.toUtf8().toStdString();
  const Game* stored = library_->find(gameId);
  if (stored == nullptr) {
    emit errorOccurred(QStringLiteral("找不到该游戏。"));
    return;
  }

  // A double click (or repeated Enter) must not start a second process while
  // the first launch of this game is still being watched.
  if (activeLaunches_.contains(id)) {
    emit errorOccurred(QStringLiteral("该游戏正在运行中，请先结束再启动。"));
    return;
  }
  // Also respect a game launched by another owner (the save wizard), which is
  // tracked through the model's running set rather than activeLaunches_.
  if (model_ != nullptr && model_->isRunning(id)) {
    emit errorOccurred(QStringLiteral("该游戏正在运行中，请先结束再启动。"));
    return;
  }

  // Work on a copy: the library entry is only mutated through updateGame so a
  // failed save cannot leave the model out of sync with disk.
  Game game = *stored;

  const QString exePath = u8(game.executable);
  if (exePath.isEmpty() || !QFileInfo(exePath).isFile()) {
    game.missing = true;
    game.launchNote = QStringLiteral("可执行文件不存在").toUtf8().toStdString();
    const VoidResult saved = library_->updateGame(game);
    if (!saved.ok) {
      qWarning() << "Saving missing state failed:" << u8(saved.error);
      Logger::warn("Saving missing state failed: " + saved.error);
    }
    model_->refreshGame(game);
    Logger::warn("Launch blocked for " + gameId +
                 ": executable missing: " + game.executable);
    emit errorOccurred(
        QStringLiteral("可执行文件不存在：%1").arg(exePath));
    return;
  }

  LaunchRequest request;
  request.executable = game.executable;
  request.arguments = game.arguments;
  request.workingDirectory = game.workingDirectory;

  Result<LaunchHandle> launched = launchProcess(request);
  if (!launched.ok) {
    // Keep the technical reason in the log and show an actionable Chinese hint
    // in the UI. External launch tools are the usual workaround for games that
    // require a locale emulator or a launcher login.
    Logger::warn("Failed to launch " + game.executable + ": " +
                 launched.error);
    game.missing = false;
    game.launchNote = QStringLiteral(
                          "启动失败，请尝试用外部工具启动（如 Locale Emulator）。")
                          .toUtf8()
                          .toStdString();
    const VoidResult saved = library_->updateGame(game);
    if (!saved.ok) {
      qWarning() << "Saving launch failure failed:" << u8(saved.error);
      Logger::warn("Saving launch failure failed: " + saved.error);
    }
    model_->refreshGame(game);
    emit errorOccurred(QStringLiteral(
        "启动失败，请尝试用外部工具启动（如 Locale Emulator）。"));
    return;
  }

  // From here on the process tree is alive and the watcher owns cleanup.
  activeLaunches_.insert(id);

  // The executable exists: clear any stale missing/launch-note state before
  // updating the launch counters.
  game.missing = false;
  game.launchNote.clear();
  const VoidResult saved = library_->updateGame(game);
  if (!saved.ok) {
    qWarning() << "Saving launch state failed:" << u8(saved.error);
    Logger::warn("Saving launch state failed: " + saved.error);
  }
  model_->refreshGame(game);

  const VoidResult marked = library_->markLaunched(gameId, time::nowIso8601());
  if (!marked.ok) {
    qWarning() << "markLaunched failed:" << u8(marked.error);
    Logger::warn("markLaunched failed: " + marked.error);
  }
  if (const Game* current = library_->find(gameId)) {
    model_->refreshGame(*current);
  }

  model_->setRunning(id, true);
  emit gameRunningChanged(id, true);
  emit runningGameCountChanged();
  Logger::info("Launched " + game.executable + " (" + gameId + ")");

  // The watcher thread needs the Job handle to outlive this function, and the
  // handle must be closed on a thread that no longer waits on it.
  auto handle = std::make_shared<LaunchHandle>(std::move(launched.value));
  const auto startedAt = std::chrono::steady_clock::now();
  QPointer<AppController> self(this);

  std::thread([self, gameId, id, handle, startedAt]() {
    const VoidResult waited =
        waitForProcessTree(handle->job, [] { return false; }, 250);
    if (!waited.ok) {
      Logger::warn("waitForProcessTree failed for " + gameId + ": " +
                   waited.error);
    }

    const qint64 seconds = static_cast<qint64>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - startedAt)
            .count());

    // The controller may have been destroyed while the game was running. In
    // that case only release the job handle: closing it never kills the game.
    if (self.isNull()) {
      handle->close();
      return;
    }

    QMetaObject::invokeMethod(
        self.data(),
        [self, gameId, id, seconds, handle, exited = waited.ok]() {
          AppController* controller = self.data();
          if (controller == nullptr) return;

          if (exited && seconds >= kMinimumSessionSeconds) {
            const VoidResult recorded = controller->library_->recordSession(
                gameId, seconds, time::nowIso8601());
            if (!recorded.ok) {
              qWarning() << "recordSession failed:" << u8(recorded.error);
              Logger::warn("recordSession failed: " + recorded.error);
            }
            if (const Game* current = controller->library_->find(gameId)) {
              controller->model_->refreshGame(*current);
            }
            emit controller->sessionRecorded(id, seconds);
          }

          // The launch is no longer active before the UI reports the game as
          // stopped, so a click right after the session ends can relaunch.
          controller->activeLaunches_.remove(id);
          controller->model_->setRunning(id, false);
          if (const Game* current = controller->library_->find(gameId)) {
            controller->model_->refreshGame(*current);
          }
          if (exited) emit controller->sessionEnded(id);
          emit controller->gameRunningChanged(id, false);
          emit controller->runningGameCountChanged();
          Logger::info("Session ended for " + gameId + " after " +
                       std::to_string(seconds) + "s");
          handle->close();
        },
        Qt::QueuedConnection);
  }).detach();
}

}  // namespace cy
