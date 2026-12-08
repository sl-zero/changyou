#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/SaveSnapshot.h"

namespace cy {

class AppController;
class LaunchHandle;

// Drives the first-run save-location wizard: captures a baseline before the
// game starts, waits for the launched game (and its process tree) to exit, then
// analyses the snapshot for directories written during the session.
//
// The state machine is idle -> capturing -> ready -> waiting -> analyzing ->
// results -> saved, with error as the failure branch. All filesystem work runs
// on detached std::threads; every property change and library mutation happens
// on the object's own (main) thread through queued calls. Closing or losing the
// watcher never terminates the game because the launch handle's job object is
// created without kill-on-close.
class SaveWizardController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)
  Q_PROPERTY(QString gameId READ gameId NOTIFY stateChanged)
  Q_PROPERTY(QVariantList candidates READ candidates NOTIFY candidatesChanged)

 public:
  explicit SaveWizardController(AppController* app, QObject* parent = nullptr);
  ~SaveWizardController() override;

  QString state() const;
  QString gameId() const;
  QVariantList candidates() const;

  Q_INVOKABLE void start(const QString& gameId);
  Q_INVOKABLE void beginFirstRun();
  Q_INVOKABLE void finishAndAnalyze();
  Q_INVOKABLE void cancel();
  // The first path becomes the primary save location. Accepts plain path
  // strings or maps with "path" / "primary" keys.
  Q_INVOKABLE void saveSelection(const QVariantList& selectedPaths);

 signals:
  void stateChanged();
  void candidatesChanged();
  void finished(const QString& gameId);
  void failed(const QString& message);

 private:
  void setState(const QString& state);
  void fail(const QString& message);
  SnapshotOptions buildOptions(const QVariantMap& details) const;
  static QVariantList toVariantList(
      const std::vector<SaveCandidate>& candidates);

  AppController* app_ = nullptr;
  QString state_ = QStringLiteral("idle");
  QString gameId_;
  QVariantList candidates_;
  SnapshotOptions options_;
  uint64_t startFileTime_ = 0;
  std::string gameName_;
  std::shared_ptr<SaveSnapshot> snapshot_;

  // Incremented whenever a new session or cancellation invalidates pending
  // background callbacks. cancelled_ lets the watcher thread skip analysis
  // after the user cancelled; it never touches or kills the game itself.
  std::atomic<bool> cancelled_{false};
  int generation_ = 0;

  // PID of the game launched by this wizard, 0 when none is being watched.
  // Main-thread only. Guards beginFirstRun against launching a second copy
  // while the wizard-owned game is still running (AppController's active
  // launch set only knows about launches it started itself).
  uint32_t launchedPid_ = 0;
  // True from a successful wizard launch until the watcher observes the whole
  // process tree gone. Cleared even after cancel, so closing the wizard does
  // not allow a second copy while the first game still runs.
  std::atomic<bool> wizardGameRunning_{false};
};

}  // namespace cy
