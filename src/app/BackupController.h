#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QVariantList>

#include "core/BackupService.h"

namespace cy {

class AppController;

// One active disk operation at a time. Listing requests coalesce to the
// latest game, while queued automatic backups retain their per-game locks.
// Workers own only snapshots. Signals and model publication stay on the GUI.
//
// All file deletion is limited to old *.zip archives under
// <dataDir>/backups/<gameId>/; save folders on disk are only ever read by
// BackupService (and written by restoreBackup itself).
class BackupController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList backups READ backups NOTIFY backupsChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
  Q_PROPERTY(QString listNotice READ listNotice NOTIFY backupsChanged)
  // True from the start of a create/restore/delete until the worker finishes,
  // including automatic backups waiting for the active operation.
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

 public:
  explicit BackupController(AppController* app, QObject* parent = nullptr);

  QVariantList backups() const;

  bool loading() const { return loading_; }
  QString listNotice() const { return listNotice_; }

  // Reads asynchronously. A missing directory is empty, while read errors
  // are visible to the user. Re-selecting a game discards stale results.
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
  void loadingChanged();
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
  void startListing();
  void publish(const QString& gameId, const QVariantList& rows, const QString& notice);

  AppController* app_ = nullptr;
  BackupService service_;
  QString gameId_;
  QVariantList backups_;
  QString listNotice_;
  quint64 listingRevision_ = 0;
  bool loading_ = false;
  bool busy_ = false;
  QQueue<QString> pending_;
};

}  // namespace cy
