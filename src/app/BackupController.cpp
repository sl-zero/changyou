#include "app/BackupController.h"

#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QMetaObject>
#include <QStringList>
#include <QPair>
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

QString u8(const std::string& text) { return QString::fromStdString(text); }

struct Listing {
  QVariantList rows;
  QString notice;
};

// Report preflight failures separately from partial writes.
struct RestoreOutcome {
  Listing listing;
  QString lookupError;
  bool preOk = false;
  std::string preError;
  std::string preBackupId;
  bool writeStarted = false;
  bool restoreOk = false;
  std::string restoreError;
  // Best-effort rollback using the just-created pre-restore archive.
  bool rollbackOk = false;
  std::string rollbackError;
};

// Check the selected record again before taking a safety snapshot. Core
// repeats the check against the actual manifest before writing any file.
QString targetIssue(const BackupRecord& record, const Game& game) {
  if (record.sourcePaths.size() != game.savePaths.size()) {
    return QStringLiteral("存档目录数量不一致（备份 %1 个，当前 %2 个），请先核对属性。")
        .arg(record.sourcePaths.size()).arg(game.savePaths.size());
  }
  for (std::size_t i = 0; i < game.savePaths.size(); ++i) {
    const auto& source = record.sourcePaths[i];
    const auto& target = game.savePaths[i].path;
    if (source != target && path::normalizeForCompare(source) != path::normalizeForCompare(target)) {
      return QStringLiteral("第 %1 个存档目录与备份不一致，请先核对属性中的路径和顺序。").arg(i + 1);
    }
  }
  return {};
}

QVariantMap recordToMap(const BackupRecord& record, const Game& game) {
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
  entry.insert(QStringLiteral("targetIssue"), targetIssue(record, game));
  return entry;
}

// Called only on a worker. Keep the actual survivors if only some archives
// can be removed, and never apply retention to an incomplete listing.
Listing readListing(const BackupService& service, const Game& game, int limit = 0) {
  Listing result;
  const auto started = std::chrono::steady_clock::now();
  const auto records = service.listBackups(game.id);
  if (!records.ok) {
    Logger::warn("Listing backups failed: " + records.error);
    result.notice = QStringLiteral("读取备份列表失败，请检查备份文件夹后刷新。");
    return result;
  }
  result.rows.reserve(static_cast<qsizetype>(records.value.size()));
  for (std::size_t i = 0; i < records.value.size(); ++i) {
    const auto& record = records.value[i];
    if (limit > 0 && i >= static_cast<std::size_t>(limit)) {
      std::error_code ec;
      std::filesystem::remove(path::fromUtf8(record.zipPath), ec);
      if (!ec) {
        Logger::info("Removed old backup " + record.id);
        continue;
      }
      Logger::warn("Cannot remove old backup " + record.id + ": " + ec.message());
      result.notice = QStringLiteral("部分旧备份无法删除，已保留在列表中。请检查文件是否被占用。");
    }
    result.rows.append(recordToMap(record, game));
  }
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - started).count();
  Logger::info("Backup list for " + game.id + ": listed=" + std::to_string(records.value.size()) +
               ", shown=" + std::to_string(result.rows.size()) + ", ms=" + std::to_string(ms));
  return result;
}

}  // namespace

BackupController::BackupController(AppController* app, QObject* parent)
    : QObject(parent),
      app_(app),
      service_(app != nullptr
                   ? std::filesystem::path(app->dataDir().toStdWString())
                   : std::filesystem::path()) {
  if (app_) connect(app_, &AppController::sessionEnded, this, [this](const QString& id) {
    if (!app_->autoBackup() || app_->gameCopy(id).savePaths.empty()) return;
    app_->lockSaves(id);
    pending_.enqueue(id);
    if (loading_ && pending_.size() == 1) emit busyChanged();
    drainQueue();
  });
}

QVariantList BackupController::backups() const { return backups_; }

void BackupController::refresh(const QString& gameId) {
  // Do not list while a create/restore worker owns the backup directory.
  if (busy()) {
    fail(QStringLiteral("正在处理存档，请稍后再打开。"));
    return;
  }
  ++listingRevision_;
  const bool start = !loading_;
  loading_ = true;
  publish(gameId, {}, {});
  if (start) {
    emit loadingChanged();
    startListing();
  }
}

void BackupController::startListing() {
  const auto revision = listingRevision_;
  const auto id = gameId_;
  const auto game = app_ ? app_->gameCopy(id) : Game{};
  (void)QtConcurrent::run([service = service_, game] {
    return game.id.empty() ? Listing{} : readListing(service, game);
  }).then(this, [this, revision, id](const Listing& result) {
    if (revision != listingRevision_) {
      startListing();
      return;
    }
    publish(id, result.rows, result.notice);
    // A listener can request another game as the rows change.
    if (revision != listingRevision_) {
      startListing();
      return;
    }
    loading_ = false;
    emit loadingChanged();
    drainQueue();
  });
}

void BackupController::publish(const QString& id, const QVariantList& rows, const QString& notice) {
  gameId_ = id;
  backups_ = rows;
  listNotice_ = notice;
  emit backupsChanged();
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
  if (busy() || loading_) {
    fail(QStringLiteral("正在处理上一个备份操作，请稍候。"));
    return;
  }
  const auto game = app_->gameCopy(gameId);
  if (game.id.empty()) {
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  beginOperation(gameId);
  (void)QtConcurrent::run([service = service_, game, backupId]() mutable {
    const auto deleted = service.deleteBackup(game.id, backupId.toStdString());
    return qMakePair(deleted, readListing(service, game));
  }).then(this, [this, gameId, backupId](const QPair<VoidResult, Listing>& result) {
    publish(gameId, result.second.rows, result.second.notice);
    finishOperation(gameId);
    if (!result.first.ok) {
      fail(QStringLiteral("删除备份失败：%1").arg(u8(result.first.error)));
      return;
    }
    Logger::info("Deleted backup " + backupId.toStdString() + " for " + gameId.toStdString());
    emit backupDeleted(backupId);
  });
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

void BackupController::createBackup(const QString& gameId) {
  startBackup(gameId, false);
}

void BackupController::startBackup(const QString& gameId, bool automatic) {
  if (app_ == nullptr) {
    fail(QStringLiteral("应用尚未初始化，请重启应用。"));
    return;
  }
  if (gameId.isEmpty()) {
    if (automatic) finishOperation(gameId);
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (!automatic && (busy() || loading_)) {
    fail(QStringLiteral("正在处理上一个备份操作，请稍候。"));
    return;
  }
  if (isRunning(gameId)) {
    if (automatic) finishOperation(gameId);
    fail(QStringLiteral("请先退出游戏再备份"));
    return;
  }

  const Game game = app_->gameCopy(gameId);
  if (game.id.empty()) {
    if (automatic) finishOperation(gameId);
    fail(QStringLiteral("找不到该游戏。"));
    return;
  }
  if (game.savePaths.empty()) {
    if (automatic) finishOperation(gameId);
    fail(QStringLiteral("尚未定位存档文件夹，请先定位存档。"));
    return;
  }

  beginOperation(gameId);
  const int limit = app_->backupRetention();
  (void)QtConcurrent::run([service = service_, game, automatic, limit]() mutable {
    const auto created = service.createBackup(game, time::nowIso8601(), automatic);
    Listing listing;
    if (created.ok && !created.value.id.empty()) listing = readListing(service, game, limit);
    return qMakePair(created, listing);
  }).then(this, [this, game, gameId, automatic](const QPair<Result<BackupRecord>, Listing>& result) {
    const auto& created = result.first;
    if (!created.ok || created.value.id.empty()) {
      finishOperation(gameId);
      if (!created.ok) fail(QStringLiteral("备份失败：%1").arg(u8(created.error)));
      return;
    }
    if (!automatic || gameId_ == gameId) publish(gameId, result.second.rows, result.second.notice);
    finishOperation(gameId);
    if (automatic) {
      emit automaticBackupCreated(u8(game.name));
    } else {
      Logger::info("Created backup " + created.value.id + " for " + game.id);
      emit backupCreated(u8(created.value.id));
    }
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
  if (busy() || loading_) {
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

  beginOperation(gameId);
  const int limit = app_->backupRetention();
  (void)QtConcurrent::run(
      [service = service_, game, backupId, limit]() mutable {
        RestoreOutcome outcome;
        const auto records = service.listBackups(game.id);
        if (!records.ok) {
          outcome.lookupError = QStringLiteral("读取备份列表失败：%1").arg(u8(records.error));
          return outcome;
        }
        const auto selected = std::find_if(records.value.begin(), records.value.end(),
            [&backupId](const BackupRecord& record) { return u8(record.id) == backupId; });
        if (selected == records.value.end()) {
          outcome.lookupError = QStringLiteral("找不到该备份，可能已被删除。请刷新后重试。");
          return outcome;
        }
        outcome.lookupError = targetIssue(*selected, game);
        if (!outcome.lookupError.isEmpty()) return outcome;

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
              service.restoreBackup(*selected, game.savePaths, &outcome.writeStarted);
          outcome.restoreOk = restored.ok;
          outcome.restoreError = restored.error;
          if (!restored.ok && outcome.writeStarted) {
            // The selected archive may have failed after overwriting some
            // targets. Re-apply the pre-restore snapshot to the same paths so
            // the save set is not left as a partial mixture.
            const VoidResult rolledBack =
                service.restoreBackup(preRestore.value, game.savePaths);
            outcome.rollbackOk = rolledBack.ok;
            outcome.rollbackError = rolledBack.error;
          }
        }

        if (outcome.preOk) {
          outcome.listing = readListing(service, game, outcome.restoreOk ? limit : 0);
        }
        return outcome;
      }).then(this, [this, game, gameId, backupId](const RestoreOutcome& outcome) {
    // Publish the safety copy and finish retention before signalling idle.
    if (outcome.preOk) publish(gameId, outcome.listing.rows, outcome.listing.notice);
    finishOperation(gameId);
    if (!outcome.lookupError.isEmpty()) {
      fail(outcome.lookupError);
      return;
    }
    if (!outcome.preOk) {
      fail(
          QStringLiteral("创建还原前备份失败，已取消还原：%1")
              .arg(u8(outcome.preError)));
      return;
    }
    if (!outcome.restoreOk) {
      if (!outcome.writeStarted) {
        fail(QStringLiteral("还原已停止，未改动存档：%1").arg(u8(outcome.restoreError)));
        return;
      }
      if (outcome.rollbackOk) {
        Logger::warn("Restore failed for " + game.id +
                     "; rolled back with pre-restore backup " +
                     outcome.preBackupId + ": " +
                     outcome.restoreError);
        fail(
            QStringLiteral("还原失败，已尝试回滚到还原前备份：%1")
                .arg(u8(outcome.restoreError)));
      } else {
        Logger::warn("Restore failed for " + game.id +
                     "; rollback failed: " +
                     outcome.rollbackError + " (restore error: " +
                     outcome.restoreError + ")");
        fail(
            QStringLiteral("还原失败，回滚失败：%1；%2")
                .arg(u8(outcome.restoreError),
                     u8(outcome.rollbackError)));
      }
      return;
    }

    Logger::info("Restored backup " + backupId.toUtf8().toStdString() +
                 " for " + game.id + " (pre-restore backup " +
                 outcome.preBackupId + ")");
    emit restoreFinished(backupId);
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

void BackupController::beginOperation(const QString& id) {
  app_->lockSaves(id);
  busy_ = true;
  emit busyChanged();
}

void BackupController::finishOperation(const QString& id) {
  // A game may finish while its old archive is being deleted. Keep the
  // save lock until that game's queued automatic backup has also finished.
  if (!pending_.contains(id)) app_->unlockSaves(id);
  busy_ = false;
  if (!pending_.isEmpty()) {
    QMetaObject::invokeMethod(this, &BackupController::drainQueue, Qt::QueuedConnection);
  } else {
    emit busyChanged();
  }
}

void BackupController::drainQueue() {
  if (busy_ || loading_ || pending_.isEmpty()) return;
  const auto id = pending_.dequeue();
  startBackup(id, true);
}

}  // namespace cy
