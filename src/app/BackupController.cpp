#include "app/BackupController.h"

#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QMetaObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "app/AppController.h"
#include "app/GameListModel.h"
#include "core/Logger.h"
#include "core/PathUtils.h"
#include "core/TimeUtils.h"
#include "core/Types.h"

namespace cy {
namespace {

constexpr int kDefaultBackupRetention = 10;

QString u8(const std::string& text) { return QString::fromStdString(text); }

// Result of the worker half of a restore. The GUI-thread half decides whether
// to publish it (generation still current) or ignore it after cancel.
struct RestoreOutcome {
  bool preOk = false;
  std::string preError;
  std::string preBackupId;
  bool restoreOk = false;
  std::string restoreError;
  // Best-effort rollback using the just-created pre-restore archive.
  bool rollbackOk = false;
  std::string rollbackError;
};

QVariantMap recordToMap(const BackupRecord& record) {
  QStringList sources;
  sources.reserve(static_cast<qsizetype>(record.sourcePaths.size()));
  for (const std::string& source : record.sourcePaths) {
    sources.append(u8(source));
  }

  QVariantMap entry;
  entry.insert(QStringLiteral("id"), u8(record.id));
  entry.insert(QStringLiteral("gameId"), u8(record.gameId));
  entry.insert(QStringLiteral("createdAt"), u8(record.createdAt));
  entry.insert(QStringLiteral("sizeBytes"),
               QVariant::fromValue<qulonglong>(record.sizeBytes));
  entry.insert(QStringLiteral("fileCount"), record.fileCount);
  entry.insert(QStringLiteral("zipPath"), u8(record.zipPath));
  entry.insert(QStringLiteral("sourcePaths"), sources);
  return entry;
}

}  // namespace

BackupController::BackupController(AppController* app, QObject* parent)
    : QObject(parent),
      app_(app),
      service_(app != nullptr
                   ? std::filesystem::path(app->dataDir().toStdWString())
                   : std::filesystem::path()) {}

QVariantList BackupController::backups() const { return backups_; }

void BackupController::refresh(const QString& gameId) {
  // Do not list while a create/restore worker owns the backup directory.
  if (busy_) return;
  reload(gameId, false);
}

void BackupController::deleteBackup(const QString& gameId,
                                    const QString& backupId) {
  if (app_ == nullptr) {
    fail(QStringLiteral("应用尚未初始化，请重启应用。"));
    return;
  }
  if (gameId.isEmpty() || backupId.isEmpty()) {
    fail(QStringLiteral("找不到该备份，可能已被删除。"));
    return;
  }
  if (busy_) {
    fail(QStringLiteral("正在处理上一个备份操作，请稍候。"));
    return;
  }
  // gameId becomes a directory component; only single safe components are
  // accepted (UUIDs in practice).
  if (gameId.contains(QLatin1Char('/')) || gameId.contains(QLatin1Char('\\')) ||
      gameId.contains(QStringLiteral(".."))) {
    fail(QStringLiteral("无效的游戏 ID。"));
    return;
  }

  const VoidResult deleted = service_.deleteBackup(
      gameId.toUtf8().toStdString(), backupId.toUtf8().toStdString());
  if (!deleted.ok) {
    fail(QStringLiteral("删除备份失败：%1").arg(u8(deleted.error)));
    return;
  }

  reload(gameId, false);
  Logger::info("Deleted backup " + backupId.toUtf8().toStdString() +
               " for " + gameId.toUtf8().toStdString());
  emit backupDeleted(backupId);
}

void BackupController::openBackupFolder(const QString& gameId) {
  if (app_ == nullptr) {
    fail(QStringLiteral("应用尚未初始化，请重启应用。"));
    return;
  }
  if (gameId.isEmpty() || gameId.contains(QLatin1Char('/')) ||
      gameId.contains(QLatin1Char('\\')) ||
      gameId.contains(QStringLiteral(".."))) {
    fail(QStringLiteral("找不到该游戏的备份目录。"));
    return;
  }

  const QDir dataDir(app_->dataDir());
  const QString folder = dataDir.filePath(QStringLiteral("backups/") + gameId);
  if (!QDir().mkpath(folder)) {
    fail(QStringLiteral("无法创建备份目录：%1").arg(folder));
    return;
  }
  if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
    fail(QStringLiteral("无法打开备份文件夹：%1").arg(folder));
    return;
  }
  Logger::info("Opened backup folder for " + gameId.toUtf8().toStdString());
}

void BackupController::reload(const QString& gameId, bool trimOldBackups) {
  gameId_ = gameId;
  backups_.clear();

  const auto started = std::chrono::steady_clock::now();
  std::size_t listedCount = 0;
  std::size_t shownCount = 0;

  if (!gameId.isEmpty()) {
    const Result<std::vector<BackupRecord>> listed =
        service_.listBackups(gameId.toUtf8().toStdString());
    if (listed.ok) {
      listedCount = listed.value.size();
      const int retention =
          app_ != nullptr ? app_->backupRetention() : kDefaultBackupRetention;
      // 0 = unlimited; never trim and show every archive.
      bool keepAll = !trimOldBackups || retention <= 0;
      if (trimOldBackups && retention > 0) {
        keepAll = !applyRetention(listed.value, retention);
      }
      // When a removal failed, show the extra archive instead of hiding it;
      // the next refresh will retry the trim.
      const std::size_t visible =
          keepAll ? listedCount
                  : std::min(listedCount, static_cast<std::size_t>(retention));
      backups_.reserve(static_cast<qsizetype>(visible));
      for (std::size_t i = 0; i < visible; ++i) {
        backups_.append(recordToMap(listed.value[i]));
      }
      shownCount = visible;
    } else {
      // A missing backup folder already comes back as an empty list; this
      // branch means the directory is unreadable. Keep the UI empty and log
      // the technical reason instead of showing an error.
      qWarning() << "Listing backups failed:" << u8(listed.error);
      Logger::warn("Listing backups failed for " + gameId.toUtf8().toStdString() +
                   ": " + listed.error);
    }
  }

  const long long elapsedMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - started)
          .count();
  if (!gameId.isEmpty()) {
    Logger::info("Backup list for " + gameId.toUtf8().toStdString() +
                 ": listed=" + std::to_string(listedCount) +
                 ", shown=" + std::to_string(shownCount) +
                 ", ms=" + std::to_string(elapsedMs));
  }

  emit backupsChanged();
}

void BackupController::createBackup(const QString& gameId) {
  if (app_ == nullptr) {
    fail(QStringLiteral("应用尚未初始化，请重启应用。"));
    return;
  }
  if (gameId.isEmpty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (busy_) {
    fail(QStringLiteral("正在处理上一个备份操作，请稍候。"));
    return;
  }
  if (isRunning(gameId)) {
    fail(QStringLiteral("请先退出游戏再备份"));
    return;
  }

  const Game game = app_->gameCopy(gameId);
  if (game.id.empty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (game.savePaths.empty()) {
    fail(QStringLiteral("尚未定位存档文件夹，请先定位存档。"));
    return;
  }

  const quint64 generation = beginOperation();
  QPointer<BackupController> self(this);
  // Capture a copy: the worker must not touch the controller's members, and
  // the copy stays valid even if the controller is destroyed.
  BackupService service = service_;
  (void)QtConcurrent::run(
      [self, service = std::move(service), game, gameId, generation]() mutable {
        Result<BackupRecord> created =
            service.createBackup(game, time::nowIso8601());
        if (self.isNull()) return;
        QMetaObject::invokeMethod(
            self.data(),
            [self, game, gameId, generation,
             created = std::move(created)]() mutable {
              BackupController* controller = self.data();
              if (controller == nullptr) return;
              if (generation != controller->generation_) {
                controller->finishCancelled();
                return;
              }
              controller->busy_ = false;
              emit controller->busyChanged();

              if (!created.ok) {
                controller->fail(
                    QStringLiteral("备份失败：%1").arg(u8(created.error)));
                return;
              }

              // One listing serves retention and the list the UI receives.
              controller->reload(gameId, true);
              Logger::info("Created backup " + created.value.id + " for " +
                           game.id);
              emit controller->backupCreated(u8(created.value.id));
            },
            Qt::QueuedConnection);
      });
}

void BackupController::restore(const QString& gameId,
                               const QString& backupId) {
  if (app_ == nullptr) {
    fail(QStringLiteral("应用尚未初始化，请重启应用。"));
    return;
  }
  if (gameId.isEmpty() || backupId.isEmpty()) {
    fail(QStringLiteral("找不到该备份，可能已被删除。"));
    return;
  }
  if (busy_) {
    fail(QStringLiteral("正在处理上一个备份操作，请稍候。"));
    return;
  }
  if (isRunning(gameId)) {
    fail(QStringLiteral("请先退出游戏再还原"));
    return;
  }

  const Game game = app_->gameCopy(gameId);
  if (game.id.empty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (game.savePaths.empty()) {
    fail(QStringLiteral("尚未定位存档文件夹，请先定位存档。"));
    return;
  }

  // Resolve the archive on the GUI thread (a small directory listing), then
  // move the actual pre-restore backup and file copy to a worker.
  const Result<std::vector<BackupRecord>> listed =
      service_.listBackups(gameId.toUtf8().toStdString());
  if (!listed.ok) {
    fail(QStringLiteral("读取备份列表失败：%1").arg(u8(listed.error)));
    return;
  }

  const BackupRecord* record = nullptr;
  for (const BackupRecord& candidate : listed.value) {
    if (u8(candidate.id) == backupId) {
      record = &candidate;
      break;
    }
  }
  if (record == nullptr) {
    fail(QStringLiteral("找不到该备份，可能已被删除。"));
    return;
  }

  // restoreBackup maps saves/<i>/ onto targets[i], so a changed path count
  // would silently write into the wrong folders. Refuse and let the user fix
  // the paths in properties first.
  if (record->sourcePaths.size() != game.savePaths.size()) {
    fail(QStringLiteral(
             "当前存档路径数量与备份不一致（备份 %1 个，当前 %2 个），"
             "请先在属性中核对存档路径。")
             .arg(static_cast<int>(record->sourcePaths.size()))
             .arg(static_cast<int>(game.savePaths.size())));
    return;
  }

  const BackupRecord selected = *record;
  const quint64 generation = beginOperation();
  QPointer<BackupController> self(this);
  BackupService service = service_;
  (void)QtConcurrent::run(
      [self, service = std::move(service), game, selected, gameId, backupId,
       generation]() mutable {
        RestoreOutcome outcome;
        // Snapshot the current saves before overwriting anything. If this
        // fails the restore is aborted so the user always keeps a way back.
        Result<BackupRecord> preRestore =
            service.createBackup(game, time::nowIso8601());
        if (!preRestore.ok) {
          outcome.preError = preRestore.error;
        } else {
          outcome.preOk = true;
          outcome.preBackupId = preRestore.value.id;
          const VoidResult restored =
              service.restoreBackup(selected, game.savePaths);
          outcome.restoreOk = restored.ok;
          outcome.restoreError = restored.error;
          if (!restored.ok) {
            // The selected archive may have failed after overwriting some
            // targets. Re-apply the pre-restore snapshot to the same paths so
            // the save set is not left as a partial mixture.
            const VoidResult rolledBack =
                service.restoreBackup(preRestore.value, game.savePaths);
            outcome.rollbackOk = rolledBack.ok;
            outcome.rollbackError = rolledBack.error;
          }
        }

        if (self.isNull()) return;
        QMetaObject::invokeMethod(
            self.data(),
            [self, game, gameId, backupId, generation,
             outcome = std::move(outcome)]() mutable {
              BackupController* controller = self.data();
              if (controller == nullptr) return;
              if (generation != controller->generation_) {
                controller->finishCancelled();
                return;
              }
              controller->busy_ = false;
              emit controller->busyChanged();

              if (!outcome.preOk) {
                controller->fail(
                    QStringLiteral("创建还原前备份失败，已取消还原：%1")
                        .arg(u8(outcome.preError)));
                return;
              }
              if (!outcome.restoreOk) {
                // The pre-restore archive is the newest record; reloading also
                // surfaces it so the user can recover even if rollback failed.
                controller->reload(gameId, true);
                if (outcome.rollbackOk) {
                  Logger::warn("Restore failed for " + game.id +
                               "; rolled back with pre-restore backup " +
                               outcome.preBackupId + ": " +
                               outcome.restoreError);
                  controller->fail(
                      QStringLiteral("还原失败，已尝试回滚到还原前备份：%1")
                          .arg(u8(outcome.restoreError)));
                } else {
                  Logger::warn("Restore failed for " + game.id +
                               "; rollback failed: " +
                               outcome.rollbackError + " (restore error: " +
                               outcome.restoreError + ")");
                  controller->fail(
                      QStringLiteral("还原失败，回滚失败：%1；%2")
                          .arg(u8(outcome.restoreError),
                               u8(outcome.rollbackError)));
                }
                return;
              }

              // Retention runs after the restore. The pre-restore archive is
              // the newest record, so trimming to 10 can never delete the
              // just-created safety copy.
              controller->reload(gameId, true);
              Logger::info("Restored backup " +
                           backupId.toUtf8().toStdString() + " for " +
                           game.id + " (pre-restore backup " +
                           outcome.preBackupId + ")");
              emit controller->restoreFinished(backupId);
            },
            Qt::QueuedConnection);
      });
}

bool BackupController::isRunning(const QString& gameId) const {
  if (app_ == nullptr) return false;
  GameListModel* model = app_->gameModel();
  return model != nullptr && model->isRunning(gameId);
}

void BackupController::fail(const QString& message) {
  qWarning() << "Backup operation failed:" << message;
  Logger::warn("Backup operation failed: " + message.toUtf8().toStdString());
  emit failed(message);
}

quint64 BackupController::beginOperation() {
  busy_ = true;
  emit busyChanged();
  return ++generation_;
}

void BackupController::finishCancelled() {
  if (!busy_) return;
  busy_ = false;
  emit busyChanged();
}

void BackupController::cancel() {
  if (!busy_) return;
  // The filesystem work cannot be interrupted safely; invalidate its result
  // and keep busy_ set until the worker reports back, so another operation
  // cannot race the old one.
  ++generation_;
  emit cancelled();
}

bool BackupController::applyRetention(
    const std::vector<BackupRecord>& records, int limit) {
  bool allRemoved = true;
  if (limit <= 0) return true;  // unlimited
  // listBackups returns newest first; keep the newest `limit` zips only.
  for (std::size_t i = static_cast<std::size_t>(limit); i < records.size();
       ++i) {
    const BackupRecord& record = records[i];
    std::error_code ec;
    std::filesystem::remove(path::fromUtf8(record.zipPath), ec);
    if (ec) {
      allRemoved = false;
      qWarning() << "Removing old backup failed:" << u8(record.zipPath)
                 << QString::fromStdString(ec.message());
      Logger::warn("Removing old backup failed: " + record.zipPath + ": " +
                   ec.message());
    } else {
      Logger::info("Removed old backup " + record.id);
    }
  }
  return allRemoved;
}

}  // namespace cy
