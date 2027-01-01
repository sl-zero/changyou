#pragma once

#include <QQmlContext>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include "app/AppController.h"
#include "app/BackupController.h"
#include "app/GameListModel.h"
#include "app/SaveWizardController.h"

namespace cy {

// Main and the test harness supply the same three engine-local objects.
// The foreign wrappers expose their actual types to qmllint/qmlcachegen
// without creating a second controller or keeping global engine state.
inline void bindControllers(QQmlEngine& engine, AppController& app,
                            SaveWizardController& wizard, BackupController& backup) {
  auto* context = engine.rootContext();
  context->setContextProperty("App", &app);
  context->setContextProperty("SaveWizard", &wizard);
  context->setContextProperty("Backup", &backup);
}

template <class T>
T* boundController(QQmlEngine* engine, const QString& name) {
  auto* controller = engine->rootContext()->contextProperty(name).value<T*>();
  Q_ASSERT(controller && controller->thread() == engine->thread());
  if (controller) QJSEngine::setObjectOwnership(controller, QJSEngine::CppOwnership);
  return controller;
}

struct AppBinding {
  Q_GADGET
  QML_FOREIGN(cy::AppController)
  QML_NAMED_ELEMENT(App)
  QML_SINGLETON
 public:
  static AppController* create(QQmlEngine* engine, QJSEngine*) {
    return boundController<AppController>(engine, QStringLiteral("App"));
  }
};

struct WizardBinding {
  Q_GADGET
  QML_FOREIGN(cy::SaveWizardController)
  QML_NAMED_ELEMENT(SaveWizard)
  QML_SINGLETON
 public:
  static SaveWizardController* create(QQmlEngine* engine, QJSEngine*) {
    return boundController<SaveWizardController>(engine, QStringLiteral("SaveWizard"));
  }
};

struct BackupBinding {
  Q_GADGET
  QML_FOREIGN(cy::BackupController)
  QML_NAMED_ELEMENT(Backup)
  QML_SINGLETON
 public:
  static BackupController* create(QQmlEngine* engine, QJSEngine*) {
    return boundController<BackupController>(engine, QStringLiteral("Backup"));
  }
};

struct LibraryModelBinding {
  Q_GADGET
  QML_FOREIGN(cy::GameListModel)
  QML_ANONYMOUS
};

}  // namespace cy
