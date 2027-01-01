#pragma once

#include <QDir>
#include <QFile>
#include <cstdio>
#include <QFontDatabase>
#include <QImage>
#include <QQmlContext>
#include <QQmlError>
#include <QTimer>

#include "app/GameListModel.h"

inline void smokeSetup(QQmlApplicationEngine& engine) {
  QObject::connect(&engine, &QQmlEngine::warnings, &engine,
                   [](const QList<QQmlError>& errors) {
    for (const auto& e : errors) fprintf(stderr, "%s\n", qPrintable(e.toString()));
  });
  const QString font = qEnvironmentVariable("CHANGYOU_CAPTURE_FONT");
  if (QFile::exists(font)) {
    const int id = QFontDatabase::addApplicationFont(font);
    const auto families = QFontDatabase::applicationFontFamilies(id);
    if (!families.isEmpty()) QFont::insertSubstitution("Microsoft YaHei UI", families.first());
  }
}

inline void captureThemes(QQuickWindow* window, cy::AppController& app) {
  window->resize(qEnvironmentVariableIsSet("CHANGYOU_CAPTURE_MINIMUM")
                     ? window->minimumSize() : QSize(1280, 800));
  const QDir output(qEnvironmentVariable("CHANGYOU_CAPTURE_DIR"));
  // The normal CI capture keeps an empty library. Optional local fixtures
  // exercise the first visible card and the existing QML dialog entry points.
  const auto scene = qEnvironmentVariable("CHANGYOU_CAPTURE_SCENE");
  QObject* dialog = nullptr;
  if (!scene.isEmpty()) {
    const auto gameId = app.gameModel()->gameIdAt(0);
    app.pinGame(gameId);
    if (scene == "properties" || scene == "backup") {
      if (auto* context = qmlContext(window))
        dialog = context->objectForName(scene + "Dialog");
      const QVariant id(gameId);
      const bool opened = dialog && (scene == "properties"
          ? QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, id))
          : QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, id),
                                      Q_ARG(QVariant, QVariant())));
      if (!opened) dialog = nullptr;
    }
  }
  QTimer::singleShot(2000, window, [window, &app, output, scene, dialog] {
    const bool hasCard = !app.pinnedGameId().isEmpty();
    const bool dialogFits = dialog && dialog->property("opened").toBool() &&
        dialog->property("width").toReal() <= window->width() &&
        dialog->property("height").toReal() <= window->height();
    if (!scene.isEmpty() && (!hasCard || (scene != "library" && !dialogFits))) {
      QCoreApplication::exit(6);
      return;
    }
    const QImage pink = window->grabWindow();
    if (pink.isNull() || !pink.save(output.filePath("sunset.png"))) {
      QCoreApplication::exit(4);
      return;
    }
    app.setBlueAccent(true);
    QTimer::singleShot(2000, window, [window, pink, output] {
      const QImage blue = window->grabWindow();
      const bool ok = !blue.isNull() && blue.size() == pink.size() &&
                      blue != pink && blue.save(output.filePath("rain.png"));
      QCoreApplication::exit(ok ? 0 : 5);
    });
  });
}
