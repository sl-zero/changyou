#pragma once

#include <QElapsedTimer>
#include <QDir>
#include <QCoreApplication>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include "app/AppController.h"
#include "app/BackupController.h"
#include "app/SaveWizardController.h"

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
  if (!root.isValid()) return 10;
  qputenv("CHANGYOU_DATA_DIR", root.path().toUtf8());
  cy::AppController app;
  cy::SaveWizardController wizard(&app);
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
  backup.refresh(id);
  if (backup.backups().size() != 1) return 19;

  // A second session overwrites the file with identical bytes.
  app.launchGame(id);
  if (app.runningGameCount() != 1) return 20;
  if (!waitForSession([&] {
        return app.runningGameCount() == 0 && !backup.busy();
      })) return 21;
  backup.refresh(id);
  if (app.gameCopy(id).playtimeSeconds < 20 || backup.backups().size() != 1) return 22;
  return 0;
}
