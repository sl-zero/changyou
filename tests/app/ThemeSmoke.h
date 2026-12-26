#pragma once

#include <QDir>
#include <QFile>
#include <cstdio>
#include <QFontDatabase>
#include <QImage>
#include <QQmlError>
#include <QTimer>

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
  window->resize(1280, 800);
  const QDir output(qEnvironmentVariable("CHANGYOU_CAPTURE_DIR"));
  QTimer::singleShot(2000, window, [window, &app, output] {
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
