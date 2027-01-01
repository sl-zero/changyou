#pragma once

#include <cstdlib>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHash>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include "app/AppController.h"
#include "app/BackupController.h"
#include "app/SaveWizardController.h"
#include "core/BackupService.h"

// Each smoke test runs in a separate process. A narrow environment update
// can leave an inherited data directory active on non-ASCII Windows paths.
// Verify the exact value read by AppController before constructing it.
inline bool isolateSessionData(const QTemporaryDir& root) {
  if (!root.isValid()) return false;
  const auto dir = root.path();
  return _wputenv_s(L"CHANGYOU_DATA_DIR", dir.toStdWString().c_str()) == 0 &&
         qEnvironmentVariable("CHANGYOU_DATA_DIR") == dir;
}

// Pump Qt's queued worker completions, with a hard stop for missing signals.
template <typename Predicate>
bool waitForSession(Predicate ready) {
  QElapsedTimer elapsed;
  elapsed.start();
  while (!ready() && elapsed.elapsed() < 45000) {
    QEventLoop loop;
    QTimer::singleShot(50, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return ready();
}

inline int runSessionSmoke() {
  QTemporaryDir root;
  if (!isolateSessionData(root)) return 10;
  cy::AppController app;
  cy::SaveWizardController wizard(
      &app, nullptr, cy::SaveWizardController::ScanScope::GameFoldersOnly);
  cy::BackupController backup(&app);
  if (!app.initialize().ok || app.autoBackup()) return 11;

  QString id;
  QObject::connect(&app, &cy::AppController::gameAdded, &app,
                   [&](const QString& added) { id = added; });
  const auto helper = QCoreApplication::applicationDirPath() + "/TestGame.exe";
  app.addGame("TestGame", QUrl::fromLocalFile(helper),
              "--sleep-ms 10500 --write-save .", QUrl::fromLocalFile(root.path()));
  if (id.isEmpty()) return 12;
  const auto save = root.filePath("save");
  if (!QDir().mkpath(save)) return 13;
  app.setSavePaths(id, {save});
  app.setAutoBackup(true);
  wizard.start(id);
  if (!waitForSession([&] { return wizard.state() == "ready"; })) return 14;
  wizard.beginFirstRun();
  if (wizard.state() != "waiting" || app.runningGameCount() != 1) return 15;
  if (!waitForSession([&] {
        return wizard.state() == "results" && !backup.busy();
      })) return 16;
  if (app.runningGameCount() != 0 || app.gameCopy(id).playtimeSeconds < 10) return 17;
  bool foundSave = false;
  for (const auto& item : wizard.candidates()) {
    const auto path = item.toMap().value("path").toString();
    if (QDir(path) == QDir(save)) foundSave = true;
  }
  if (!foundSave) return 18;
  wizard.saveSelection({save});
  if (wizard.state() != "saved") return 23;
  QFile log(root.filePath("logs/app.log"));
  if (!log.open(QIODevice::ReadOnly) ||
      !log.readAll().contains("source=launcher")) return 24;
  log.close();
  backup.refresh(id);
  if (!waitForSession([&] { return !backup.loading(); })) return 86;
  if (backup.backups().size() != 1) return 19;

  // A second session overwrites the file with identical bytes.
  app.launchGame(id);
  if (app.runningGameCount() != 1) return 20;
  if (!waitForSession([&] {
        return app.runningGameCount() == 0 && !backup.busy();
      })) return 21;
  backup.refresh(id);
  if (!waitForSession([&] { return !backup.loading(); })) return 86;
  if (app.gameCopy(id).playtimeSeconds < 20 || backup.backups().size() != 1) return 22;
  return 0;
}

inline int runRollbackSmoke() {
  QTemporaryDir root(QDir::temp().filePath(QStringLiteral("畅游 テスト-XXXXXX")));
  if (!isolateSessionData(root)) return 30;
  QString id, failure;
  cy::AppController app;
  cy::BackupController backup(&app);
  cy::SaveWizardController wizard(
      &app, nullptr, cy::SaveWizardController::ScanScope::GameFoldersOnly);
  if (!app.initialize().ok) return 31;
  QObject::connect(&app, &cy::AppController::gameAdded, &app,
                   [&](const QString& added) { id = added; });
  QObject::connect(&backup, &cy::BackupController::failed, &app,
                   [&](const QString& reason) { failure = reason; });
  const auto helper = QCoreApplication::applicationDirPath() + "/TestGame.exe";
  app.addGame("Rollback", QUrl::fromLocalFile(helper), "--sleep-ms 300",
              QUrl::fromLocalFile(root.path()));
  if (id.isEmpty()) return 32;
  const auto a = root.filePath("a"), b = root.filePath("b");
  auto put = [](const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
  };
  auto read = [](const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
  };
  if (!QDir().mkpath(a) || !QDir().mkpath(b + "/blocked") ||
      !put(a + "/slot.sav", "archive") || !put(a + "/extra.sav", "extra") ||
      !put(b + "/blocked/file.sav", "archive")) return 33;
  app.setSavePaths(id, {a, b});
  // Use an earlier time so the test exercises rollback independently of ID collisions.
  cy::BackupService service(std::filesystem::path(root.path().toStdWString()));
  auto original = service.createBackup(app.gameCopy(id), "2020-01-01T00:00:00Z");
  if (!original.ok) return 34;
  const auto selected = QString::fromStdString(original.value.id);
  const QByteArray current("a\0b", 3);
  if (!put(a + "/slot.sav", current) || !QFile::remove(a + "/extra.sav") ||
      !QFile::remove(b + "/blocked/file.sav") || !QDir().rmdir(b + "/blocked") ||
      !put(b + "/blocked", "keep")) return 35;
  qsizetype visibleWhenIdle = -1;
  QObject::connect(&backup, &cy::BackupController::busyChanged, &app, [&] {
    if (!backup.busy()) visibleWhenIdle = backup.backups().size();
  });
  backup.restore(id, selected);
  if (!backup.busy()) return 36;
  app.launchGame(id);
  app.setSavePaths(id, {a});
  if (app.runningGameCount() || app.gameCopy(id).savePaths.size() != 2) return 37;
  if (!waitForSession([&] { return !backup.busy(); })) return 38;
  if (!failure.contains("已尝试回滚") || backup.backups().size() != 2 ||
      read(a + "/slot.sav") != current || QFile::exists(a + "/extra.sav") ||
      read(b + "/blocked") != "keep") return 39;

  if (visibleWhenIdle != 2) return 41;

  // The conflicting file can be read for the snapshot but cannot be overwritten.
  const auto blocked = b + "/blocked";
  auto permissions = QFile::permissions(blocked);
  if (!QFile::setPermissions(blocked, QFileDevice::ReadOwner)) return 42;
  failure.clear();
  backup.restore(id, selected);
  const bool done = waitForSession([&] { return !backup.busy(); });
  if (!QFile::setPermissions(blocked, permissions | QFileDevice::WriteOwner)) return 43;
  if (!done || !failure.contains("回滚失败") || visibleWhenIdle != 3 ||
      read(a + "/slot.sav") != current || QFile::exists(a + "/extra.sav") ||
      read(blocked) != "keep") return 44;

  // A launch before the baseline completes must not start a process.
  wizard.start(id);
  wizard.beginFirstRun();
  if (app.runningGameCount()) return 40;
  if (!waitForSession([&] { return wizard.state() == "ready"; })) return 45;
  wizard.beginFirstRun();
  wizard.cancel();
  app.launchGame(id);
  if (app.runningGameCount() != 1 || wizard.state() != "idle") return 46;
  if (!waitForSession([&] { return app.runningGameCount() == 0; })) return 47;
  if (wizard.state() != "idle" || app.gameCopy(id).playtimeSeconds != 0) return 48;
  return 0;
}

// Hold the worker pool until all three real helper processes have exited.
// The first backup will fail. The two waiting games must stay locked and
// drain in exit order, with a single transition back to idle.
inline int runListingSmoke() {
  QTemporaryDir root;
  if (!isolateSessionData(root)) return 70;
  QStringList ids;
  QString failure;
  cy::AppController app;
  cy::BackupController backup(&app);
  if (!app.initialize().ok) return 71;
  QObject::connect(&app, &cy::AppController::gameAdded, &app,
                   [&](const QString& id) { ids.append(id); });
  QObject::connect(&backup, &cy::BackupController::failed, &app,
                   [&](const QString& message) { failure = message; });
  cy::BackupService service(std::filesystem::path(root.path().toStdWString()));
  const auto helper = QCoreApplication::applicationDirPath() + "/TestGame.exe";
  for (int i = 0; i < 2; ++i) {
    const auto name = QStringLiteral("Listing%1").arg(i);
    const auto work = root.filePath(name);
    const auto exe = work + "/TestGame.exe";
    if (!QDir().mkpath(work + "/save") || !QFile::copy(helper, exe)) return 72;
    QFile file(work + "/save/game.sav");
    if (!file.open(QIODevice::WriteOnly) || file.write("slot") != 4) return 73;
    file.close();
    app.addGame(name, QUrl::fromLocalFile(exe), {}, QUrl::fromLocalFile(work));
    if (ids.size() != i + 1 || !app.setSavePaths(ids[i], {work + "/save"})) return 74;
    if (!service.createBackup(app.gameCopy(ids[i]), "2020-01-01T00:00:00Z").ok) return 75;
  }

  auto loading = [&] { return backup.loading(); };
  auto idle = [&] { return !backup.busy() && !loading(); };
  bool stale = false;
  QObject::connect(&backup, &cy::BackupController::backupsChanged, &app, [&] {
    for (const auto& entry : backup.backups())
      if (entry.toMap().value("gameId") != ids.last()) stale = true;
  });
  // Occupy the pool. Refresh must return immediately and expose no selectable
  // rows; the first result must never appear after selecting another game.
  auto* pool = QThreadPool::globalInstance();
  const int threads = pool->maxThreadCount();
  pool->setMaxThreadCount(1);
  QSemaphore ready, release;
  auto blocker = QtConcurrent::run([&] { ready.release(); release.acquire(); });
  const bool blocked = ready.tryAcquire(1, 5000);
  backup.refresh(ids.first());
  backup.refresh(ids.last());
  const bool waiting = loading() && backup.backups().isEmpty();
  release.release();
  blocker.waitForFinished();
  pool->setMaxThreadCount(threads);
  if (!blocked || !waiting || !waitForSession(idle) || stale || backup.backups().size() != 1)
    return 76;

  const auto id = ids.last();
  const auto selected = backup.backups().first().toMap().value("id").toString();
  const auto save = root.filePath("Listing1/save");
  if (!app.setSavePaths(id, {root.filePath("Listing0/save")})) return 77;
  backup.refresh(id);
  if (!waitForSession(idle) || backup.backups().size() != 1 ||
      backup.backups().first().toMap().value("targetIssue").toString().isEmpty()) return 78;
  backup.restore(id, selected);
  if (!waitForSession(idle) || !failure.contains("不一致") ||
      service.listBackups(id.toStdString()).value.size() != 1) return 79;
  if (!app.setSavePaths(id, {save})) return 80;

  // If an old archive is locked, show it, but never show its successfully
  // deleted neighbors. A failed restore must not trigger retention at all.
  app.setBackupRetention(5);
  for (int i = 2; i < 8; ++i) {
    const auto when = "2020-01-0" + std::to_string(i) + "T00:00:00Z";
    if (!service.createBackup(app.gameCopy(id), when).ok) return 81;
  }
  const auto first = root.filePath("backups/" + id + "/" + selected + ".zip");
  const HANDLE lock = CreateFileW(first.toStdWString().c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (lock == INVALID_HANDLE_VALUE) return 82;
  failure.clear();
  backup.createBackup(id);
  const bool done = waitForSession(idle);
  CloseHandle(lock);
  if (backup.listNotice().isEmpty()) return 83;
  if (!done || backup.backups().size() != 6 ||
      service.listBackups(id.toStdString()).value.size() != 6 ||
      backup.backups().last().toMap().value("id") != selected) return 84;
  backup.deleteBackup(id, selected);
  if (!backup.busy() || !waitForSession(idle) || backup.backups().size() != 5 ||
      QFile::exists(first) || !QFile::exists(save + "/game.sav")) return 85;
  return 0;
}

inline int runQueueSmoke() {
  QTemporaryDir root;
  if (!isolateSessionData(root)) return 50;
  QStringList added, ended, completed;
  QHash<QString, QString> paths;
  int failures = 0, idle = 0;
  cy::AppController app;
  cy::BackupController backup(&app);
  if (!app.initialize().ok) return 51;
  QObject::connect(&app, &cy::AppController::gameAdded, &app,
                   [&](const QString& id) { added.append(id); });
  QObject::connect(&app, &cy::AppController::sessionEnded, &app,
                   [&](const QString& id) { ended.append(id); });
  QObject::connect(&backup, &cy::BackupController::automaticBackupCreated, &app,
                   [&](const QString& name) { completed.append(name); });
  QObject::connect(&backup, &cy::BackupController::failed, &app, [&] { ++failures; });
  QObject::connect(&backup, &cy::BackupController::busyChanged, &app, [&] {
    if (!backup.busy()) ++idle;
  });
  app.setAutoBackup(true);
  const auto helper = QCoreApplication::applicationDirPath() + "/TestGame.exe";
  for (int i = 0; i < 3; ++i) {
    const auto name = QStringLiteral("Queue%1").arg(i);
    const auto work = root.filePath(name);
    const auto exe = work + "/TestGame.exe";
    if (!QDir().mkpath(work + "/save") || !QFile::copy(helper, exe)) return 52;
    app.addGame(name, QUrl::fromLocalFile(exe), "--sleep-ms 300 --write-save .",
                QUrl::fromLocalFile(work));
    if (added.size() != i + 1) return 53;
    paths.insert(added.last(), work + "/save");
    app.setSavePaths(added.last(), {paths.value(added.last())});
  }

  auto* pool = QThreadPool::globalInstance();
  const int threads = pool->maxThreadCount();
  pool->setMaxThreadCount(1);
  QSemaphore ready, release;
  auto blocker = QtConcurrent::run([&] { ready.release(); release.acquire(); });
  const auto whileQueued = [&]() -> int {
    if (!ready.tryAcquire(1, 5000)) return 54;
    for (const auto& id : added) app.launchGame(id);
    if (app.runningGameCount() != 3 ||
        !waitForSession([&] { return ended.size() == 3; })) return 55;
    if (!backup.busy() || idle || !completed.empty() || failures) return 56;
    for (const auto& id : ended) {
      app.setSavePaths(id, {root.path()});
      app.launchGame(id);
      const auto game = app.gameCopy(id);
      if (app.runningGameCount() || game.savePaths.size() != 1 ||
          QString::fromStdString(game.savePaths.front().path) != paths.value(id)) return 57;
    }
    if (!QDir().rename(paths.value(ended.first()), root.filePath("held"))) return 58;
    return 0;
  }();
  release.release();
  blocker.waitForFinished();
  pool->setMaxThreadCount(threads);
  if (whileQueued) return whileQueued;
  if (!waitForSession([&] { return !backup.busy(); })) return 59;
  if (failures != 1 || idle != 1 || completed.size() != 2) return 60;
  for (int i = 0; i < ended.size(); ++i) {
    const auto& id = ended[i];
    backup.refresh(id);
    if (!waitForSession([&] { return !backup.loading(); })) return 86;
    if (backup.backups().size() != (i == 0 ? 0 : 1)) return 61;
    if (i && completed[i - 1] != QString::fromStdString(app.gameCopy(id).name)) return 62;
    app.setSavePaths(id, {root.filePath("held")});
    if (QString::fromStdString(app.gameCopy(id).savePaths.front().path)
        != root.filePath("held")) return 63;
  }
  return 0;
}
