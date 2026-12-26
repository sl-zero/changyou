#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QVariantList>

#include "core/BackupService.h"

namespace cy {

class AppController;

// QML-facing wrapper around BackupService. Archive creation, the pre-restore
// safety backup, and the restore copy run on a worker thread; retention and
// the published backup list are applied on the GUI thread only after the
// worker finishes. Closing the dialog leaves the worker active.
//
// All file deletion is limited to old *.zip archives under
// <dataDir>/backups/<gameId>/; save folders on disk are only ever read by
// BackupService (and written by restoreBackup itself).
class BackupController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList backups READ backups NOTIFY backupsChanged)
  // True from the start of a create/restore until the worker finishes,
  // including automatic backups waiting for the active operation.
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

 public:
  explicit BackupController(AppController* app, QObject* parent = nullptr);

  QVariantList backups() const;

  // Reloads the backup list for gameId. A missing or unreadable backup
  // directory yields an empty list rather than an error.
  Q_INVOKABLE void refresh(const QString& gameId);

  // Verifies the game is stopped and has save paths, creates a zip on a
  // worker thread, then trims older archives, refreshes the list and emits
  // backupCreated.
  Q_INVOKABLE void createBackup(const QString& gameId);

  // Verifies the game is stopped, takes a pre-restore backup and restores the
  // selected archive over the game's current save paths on a worker thread.
  // If the restore fails after writing anything, the same pre-restore archive
  // is re-applied to the same targets (best-effort rollback) before reporting.
  Q_INVOKABLE void restore(const QString& gameId, const QString& backupId);

  // Deletes one archive (and a leftover .zip.tmp sidecar) for the game. Saves
  // under the configured save folders are never touched.
  Q_INVOKABLE void deleteBackup(const QString& gameId,
                                const QString& backupId);

  // Opens <dataDir>/backups/<gameId>/ in Explorer via QDesktopServices.
  Q_INVOKABLE void openBackupFolder(const QString& gameId);

  bool busy() const { return busy_ || !pending_.isEmpty(); }

 signals:
  void backupsChanged();
  void busyChanged();
  void backupCreated(const QString& backupId);
  void backupDeleted(const QString& backupId);
  void restoreFinished(const QString& backupId);
  void failed(const QString& message);
  void automaticBackupCreated(const QString& name);

 private:
  bool isRunning(const QString& gameId) const;
  void fail(const QString& message);
  void startBackup(const QString& id, bool automatic);
  void beginOperation(const QString& id);
  void finishOperation(const QString& id);
  void drainQueue();
  // Lists backups once, optionally trims older zips using the same listing,
  // and publishes the result. Used by refresh and after create/restore so a
  // mutation never lists the directory twice.
  void reload(const QString& gameId, bool trimOldBackups);
  // Deletes records beyond the newest App.backupRetention archives (0 means
  // unlimited). Records come from BackupService, so anything removed here is a
  // validated archive inside the game's own backup directory; corrupt files
  // and save folders are never touched. Returns false when any removal failed.
  bool applyRetention(const std::vector<BackupRecord>& records, int limit);

  AppController* app_ = nullptr;
  BackupService service_;
  QString gameId_;
  QVariantList backups_;
  bool busy_ = false;
  QQueue<QString> pending_;
};

}  // namespace cy
