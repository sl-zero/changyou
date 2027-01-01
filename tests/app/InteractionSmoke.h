#pragma once

#include <cstdio>

#include <QFileInfo>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtTest/QTest>

#include "SessionSmoke.h"
#include "app/GameListModel.h"
#include "app/QmlBindings.h"

// Dispatch real pointer/keyboard events to the offscreen Qt Quick window.
// Popups and delegates can live outside the QObject parent tree.
namespace interaction {
inline QQuickItem* visibleItem(QQuickItem* root, const QString& name) {
  if (!root || !root->isVisible()) return nullptr;
  if (root->objectName() == name) return root;
  for (auto* child : root->childItems()) {
    if (auto* item = visibleItem(child, name)) return item;
  }
  return nullptr;
}

inline bool click(QQuickWindow* window, QQuickItem* item) {
  if (!item || !item->isVisible() || !item->isEnabled()) return false;
  const auto pos = item->mapToScene(item->boundingRect().center()).toPoint();
  if (!window->contentItem()->contains(pos)) return false;
  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, pos);
  return true;
}

inline bool capture(QQuickWindow* window, const QString& file) {
  const QString output = qEnvironmentVariable("CHANGYOU_INTERACTION_CAPTURE_DIR");
  if (output.isEmpty()) return true;
  QTest::qWait(200);
  return window->grabWindow().save(QDir(output).filePath(file));
}

inline int fail(const char* step) {
  std::fprintf(stderr, "Interaction failed at %s\n", step);
  return 1;
}

struct Session {
  QQuickWindow* window;
  cy::AppController& app;
  cy::SaveWizardController& wizard;
  QString exe;
};

inline int library(const Session& session) {
  auto* window = session.window;
  auto& app = session.app;
  auto* context = qmlContext(window);
  auto* combo = qobject_cast<QQuickItem*>(context->objectForName("sortCombo"));
  auto* properties = context->objectForName("propertiesDialog");
  if (!combo || !properties) return fail("library controls");
  const auto id = app.gameModel()->gameIdAt(0);
  if (id.isEmpty()) return fail("empty library");
  app.pinGame(id);
  auto find = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  if (!QTest::qWaitFor([&]{ return find("gamePropertiesButton") != nullptr; }) ||
      !click(window, find("gamePropertiesButton")) ||
      !QTest::qWaitFor([&]{ return properties->property("opened").toBool(); }) ||
      properties->property("gameId").toString() != id || app.runningGameCount())
    return fail("gear opens selected game without launch");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!QTest::qWaitFor([&]{ return !properties->property("visible").toBool(); }))
    return fail("close properties");
  if (!click(window, combo) || !QTest::qWaitFor([&]{ return find("comboOption0") != nullptr; }))
    return fail("open sort menu");
  auto* first = find("comboOption0");
  if (!click(window, first) || !QTest::qWaitFor([&]{ return app.sortMode() == "name"; }))
    return fail("choose sort by name");
  if (!QTest::qWaitFor([&]{ return !find("comboOption0"); }) || !click(window, combo) ||
      !QTest::qWaitFor([&]{ return find("comboOption1") != nullptr; }))
    return fail("reopen sort menu");
  QTest::keyClick(window, Qt::Key_Down);
  auto* highlighted = find("comboOption1");
  if (!highlighted || combo->property("highlightedIndex").toInt() != 1 ||
      !highlighted->property("highlighted").toBool())
    return fail("visible keyboard highlight");
  if (!capture(window, "sort.png")) return fail("capture sort popup");
  QTest::keyClick(window, Qt::Key_Return);
  if (!QTest::qWaitFor([&]{ return app.sortMode() == "recent"; }) ||
      app.runningGameCount()) return fail("keyboard sort without launch");
  if (!click(window, combo) || !QTest::qWaitFor([&]{ return find("comboOption2") != nullptr; }))
    return fail("reopen for Escape");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!QTest::qWaitFor([&]{ return !find("comboOption2"); }) ||
      app.sortMode() != "recent" || app.pinnedGameId() != id)
    return fail("Escape dismisses only popup");
  QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
  QTest::keyClick(window, Qt::Key_Z);
  if (app.searchText().isEmpty() || app.gameModel()->rowCount() != 0)
    return fail("search with no results");
  QTest::keyClick(window, Qt::Key_Return);
  QTest::keyClick(window, Qt::Key_Escape);
  if (!app.searchText().isEmpty() || app.gameModel()->rowCount() != 1 ||
      app.gameCopy(id).launchCount != 0)
    return fail("Escape restores search without launching");
  return 0;
}

inline int discovery(const Session& session) {
  const auto& [window, app, wizard, exe] = session;
  auto* context = qmlContext(window);
  auto* add = context->objectForName("addDialog");
  auto* dialog = context->objectForName("saveWizardDialog");
  auto find = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  const QVariant selected = QUrl::fromLocalFile(exe);
  if (!add || !dialog ||
      !QMetaObject::invokeMethod(add, "openWithExe", Q_ARG(QVariant, selected)) ||
      !QTest::qWaitFor([&]{ return add->property("opened").toBool() && !app.scanInProgress(); }))
    return fail("load TestGame");
  const auto* now = find("locateNow");
  if (!now || !now->property("checked").toBool() ||
      !click(window, find("confirmAddGame"))) return fail("default locate now");
  if (!QTest::qWaitFor([&]{ return dialog->property("opened").toBool(); }) ||
      app.totalGameCount() != 1 || wizard.gameId() != app.gameModel()->gameIdAt(0) ||
      !waitForSession([&]{ return wizard.state() == "ready"; }))
    return fail("automatic wizard after addition");
  if (!capture(window, "observe.png")) return fail("capture observation options");
  const auto id = wizard.gameId();
  const auto expected = QFileInfo(exe).absolutePath() + "/save";
  QFile slot(expected + "/slot.sav");
  if (!slot.open(QIODevice::WriteOnly) || slot.write("save") != 4)
    return fail("write synthetic external save");
  slot.close();
  const auto makeProfiles = [&](const QString& prefix, int count) {
    for (int i = 1; i <= count; ++i) {
      const auto profile = QFileInfo(exe).absolutePath() + prefix + QString::number(i);
      if (!QDir().mkpath(profile)) return false;
      QFile settings(profile + "/settings.json");
      if (!settings.open(QIODevice::WriteOnly) || settings.write("{}") != 2)
        return false;
    }
    return true;
  };
  if (!makeProfiles("/profile-", 5)) return fail("add unrelated settings");
  if (!click(window, find("analyzeExternal"))) return fail("analyze external save");
  if (!waitForSession([&]{ return wizard.state() == "results"; }))
    return fail("analyze complete");
  auto* save = find("confirmSavePaths");
  if (!save || save->isEnabled() || !app.gameCopy(id).savePaths.empty())
    return fail("no implicit choice");
  const auto paths = wizard.candidates();
  int rank = -1;
  for (int i = 0; i < paths.size(); ++i) {
    if (QDir(paths[i].toMap().value("path").toString()) == QDir(expected)) rank = i;
  }
  if (paths.size() < 6 || rank != 0) return fail("slot outranks five unrelated folders");
  const auto name = QStringLiteral("saveChoice%1").arg(rank);
  if (!QTest::qWaitFor([&]{ return find(name) != nullptr; }) ||
      !click(window, find(name)) || !QTest::qWaitFor([&]{ return save->isEnabled(); }))
    return fail("enable save on explicit choice");
  if (!capture(window, "results.png")) return fail("capture candidate list");
  if (!click(window, find(name)) || save->isEnabled() || !click(window, find(name)) ||
      !click(window, save) ||
      !QTest::qWaitFor([&]{ return !dialog->property("visible").toBool(); }))
    return fail("uncheck, recheck and save");
  const auto game = app.gameCopy(id);
  if (game.savePaths.size() != 1 || !game.savePaths.front().primary ||
      QDir(QString::fromStdString(game.savePaths.front().path)) != QDir(expected) ||
      game.launchCount != 0 || game.playtimeSeconds != 0 || app.runningGameCount())
    return fail("persist only chosen path without a tracked session");

  // Choose the very same folder manually. Its former rank must not be used.
  const auto reopen = [&] {
    return QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QVariant(id))) &&
           QTest::qWaitFor([&]{ return dialog->property("opened").toBool() &&
                                       wizard.state() == "ready"; });
  };
  if (!reopen()) return fail("reopen for manual fallback");
  if (!slot.open(QIODevice::WriteOnly) || slot.write("new save") != 8)
    return fail("update synthetic save");
  slot.close();
  if (!click(window, find("analyzeExternal")) ||
      !waitForSession([&]{ return wizard.state() == "results"; }) ||
      wizard.candidates().isEmpty() ||
      !QTest::qWaitFor([&]{ return find("saveChoice0") != nullptr; }) ||
      !click(window, find("saveChoice0")) || !save->isEnabled())
    return fail("reselect existing path");

  // A pending backup can reject the same path already in the library. This
  // must not close the wizard, lose the selection or log another success.
  app.lockSaves(id);
  const bool submitted = click(window, save);
  app.unlockSaves(id);
  if (!submitted || wizard.state() != "results" || !save->isEnabled() ||
      dialog->property("errorText").toString().isEmpty())
    return fail("keep the selection on a rejected update to the same path");
  if (!click(window, find("manualSaveTab")) || save->isEnabled())
    return fail("manual tab starts with no selection");
  const QVariant folder = QUrl::fromLocalFile(expected);
  if (!QMetaObject::invokeMethod(dialog, "addManualFolder", Q_ARG(QVariant, folder)) ||
      !click(window, save) ||
      !QTest::qWaitFor([&]{ return !dialog->property("visible").toBool(); }))
    return fail("manual path fallback");

  // Scroll past the first screen and select in reverse order across the
  // top-five boundary. Rank, not click order, determines the primary path.
  if (!reopen() || !makeProfiles("/new-profile-", 6) ||
      !click(window, find("analyzeExternal")) ||
      !waitForSession([&]{ return wizard.state() == "results"; }))
    return fail("prepare another ranked list");
  const auto choicesByRank = wizard.candidates();
  if (choicesByRank.size() != 6) {
    std::fprintf(stderr, "Expected six candidates, got %lld\n",
                 static_cast<long long>(choicesByRank.size()));
    return fail("ranked list length");
  }
  if (!QTest::qWaitFor([&]{ return find("saveChoice0") != nullptr; }))
    return fail("initial viewport");
  auto* list = find("saveChoice0");
  while (list && list->metaObject()->indexOfMethod("positionViewAtEnd()") < 0)
    list = list->parentItem();
  if (!list || !QMetaObject::invokeMethod(list, "positionViewAtEnd"))
    return fail("scroll candidate list");
  if (!QTest::qWaitFor([&]{
        auto* last = find("saveChoice5");
        return last && find("saveChoice4") &&
               list->contains(last->mapToItem(list, last->boundingRect().center()));
      })) return fail("reveal fifth and sixth candidates");
  if (!capture(window, "scrolled.png")) return fail("capture scrolled list");
  auto* last = find("saveChoice5");
  if (!last) return fail("missing sixth candidate");
  for (auto* parent = last->parentItem(); parent; parent = parent->parentItem()) {
    if (!parent->clip()) continue;
    const auto bounds = last->mapRectToItem(parent, last->boundingRect());
    if (!parent->boundingRect().contains(bounds)) {
      qWarning() << "Clipped last checkbox" << bounds << parent->boundingRect();
      return fail("sixth checkbox must fit inside each viewport");
    }
  }
  if (!click(window, last) || dialog->property("primaryIndex").toInt() != 5)
    return fail("select sixth");
  if (!click(window, find("saveChoice4")) || dialog->property("primaryIndex").toInt() != 4)
    return fail("select fifth as primary");
  if (!click(window, save) ||
      !QTest::qWaitFor([&]{ return !dialog->property("visible").toBool(); }))
    return fail("confirm multiple paths");
  const auto stored = app.gameCopy(id).savePaths;
  if (stored.size() != 2 || !stored[0].primary || stored[1].primary ||
      stored[0].path != choicesByRank[4].toMap().value("path").toString().toStdString() ||
      stored[1].path != choicesByRank[5].toMap().value("path").toString().toStdString())
    return fail("persist by rank rather than click order");

  QFile log(app.dataDir() + "/logs/app.log");
  if (!log.open(QIODevice::ReadOnly)) return fail("open session log");
  const auto lines = log.readAll().split('\n');
  int choices = 0;
  for (const auto& line : lines) {
    if (!line.contains("Save selection:")) continue;
    if (line.contains(expected.toUtf8()) ||
        (choices == 0 && (!line.contains("source=external") ||
                          !line.trimmed().endsWith("ranks=" + QByteArray::number(rank + 1)))) ||
        (choices == 1 && (!line.contains("source=manual") || !line.contains("ranks=-"))) ||
        (choices == 2 && !line.trimmed().endsWith("source=external offered=6 ranks=5,6")))
      return fail("selection record exposes paths or mislabels the choice");
    ++choices;
  }
  return choices == 3 ? 0 : fail("expected three explicit choices");
}
}  // namespace interaction

inline int runInteractionSmoke(int (*test)(const interaction::Session&), int gameCount,
                               bool withArt = false) {
  QTemporaryDir root;
  if (!isolateSessionData(root)) return interaction::fail("isolation");
  const auto exe = root.filePath("星灯车站/TestGame.exe");
  if (!QDir().mkpath(root.filePath("星灯车站/save")) ||
      !QFile::copy(QCoreApplication::applicationDirPath() + "/TestGame.exe", exe))
    return interaction::fail("fixture");
  cy::AppController app;
  cy::SaveWizardController wizard(
      &app, nullptr, cy::SaveWizardController::ScanScope::GameFoldersOnly);
  cy::BackupController backup(&app);
  if (!app.initialize().ok) return interaction::fail("initialize");
  if (app.appVersion() != QStringLiteral(CHANGYOU_VERSION))
    return interaction::fail("settings version differs from the build");
  const QStringList titles{"星灯车站", "海岸来信", "月夜城堡", "雨后森林", "暮色航线", "极光日记"};
  for (int i = 0; i < gameCount; ++i) {
    const auto title = titles.value(i, QStringLiteral("旅途 %1").arg(i));
    const auto path = root.filePath(title + "/TestGame.exe");
    if (i && (!QDir().mkpath(root.filePath(title)) || !QFile::copy(exe, path)))
      return interaction::fail("additional test game");
    QString cover;
    if (withArt) {
      const auto image = QStringLiteral("cover-fallback-0%1.webp").arg(i % 6 + 1);
      cover = "covers/" + image;
      if (!QDir().mkpath(root.filePath("covers")) ||
          !QFile::copy(":/assets/images/" + image, root.filePath(cover)))
        return interaction::fail("test cover");
    }
    app.addGame(title, QUrl::fromLocalFile(path), "", QUrl::fromLocalFile(root.path()), cover);
  }
  if (app.totalGameCount() != gameCount) return interaction::fail("test game count");
  QQmlApplicationEngine engine;
  cy::bindControllers(engine, app, wizard, backup);
  engine.loadFromModule("ChangYou", "Main");
  if (engine.rootObjects().isEmpty()) return interaction::fail("QML root");
  for (const auto* name : {"App", "SaveWizard", "Backup"}) {
    const int type = qmlTypeId("ChangYou", 1, 0, name);
    auto* registered = type >= 0 ? engine.singletonInstance<QObject*>(type) : nullptr;
    auto* supplied = engine.rootContext()->contextProperty(name).value<QObject*>();
    if (!registered || registered != supplied) {
      qWarning() << "Singleton" << name << type << registered << supplied;
      return interaction::fail("QML singleton identity");
    }
  }
  auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
  if (!window || !qmlContext(window)) return interaction::fail("window context");
  // Baseline logical viewport is independent of the virtual screen chosen
  // by Qt's offscreen platform. CompactPages also checks a smaller work area.
  window->resize(QSize(1080, 680));
  if (!QTest::qWaitForWindowExposed(window)) return interaction::fail("expose");
  return test({window, app, wizard, exe});
}
