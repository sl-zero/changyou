#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

#include "core/SaveSnapshot.h"

namespace cy {

class AppController;

// Drives the first-run save-location wizard: captures a baseline before the
// game starts, waits for the launched game (and its process tree) to exit, then
// analyses the snapshot for directories written during the session.
//
// The state machine is idle -> capturing -> ready -> waiting -> analyzing ->
// results -> saved, with error as the failure branch. All filesystem work runs
// in QtConcurrent workers; every property change and library mutation happens
// on the object's own (main) thread through bound continuations. Losing the
// watcher never terminates the game because the launch handle's job object is
// created without kill-on-close.
class SaveWizardController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)
  Q_PROPERTY(QString gameId READ gameId NOTIFY stateChanged)
  Q_PROPERTY(QVariantList candidates READ candidates NOTIFY candidatesChanged)

 public:
  enum class ScanScope { AllRoots, GameFoldersOnly };
  explicit SaveWizardController(AppController* app, QObject* parent = nullptr,
                                ScanScope scope = ScanScope::AllRoots);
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
  Q_INVOKABLE void saveSelection(const QVariantList& selectedPaths,
                                 bool manual = false);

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
  const ScanScope scope_;
  QString state_ = QStringLiteral("idle");
  QString gameId_;
  QVariantList candidates_;
  std::stop_source scanStop_;
  SnapshotOptions options_;
  uint64_t startFileTime_ = 0;
  bool externalObservation_ = false;
  std::string gameName_;
  std::shared_ptr<SaveSnapshot> snapshot_;

  // Only GUI-thread continuations consult this value.
  int generation_ = 0;
};

}  // namespace cy
