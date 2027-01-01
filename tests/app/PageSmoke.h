#pragma once

#include <QScreen>

#include "MotionSmoke.h"

namespace interaction {
// Exercise real popups at the minimum size with synthetic data only. Optional
// native snapshots use this same path, with no production data or file pickers.
inline int pages(const Session& session) {
  auto* window = session.window;
  auto& app = session.app;
  auto* context = qmlContext(window);
  auto* settings = context->objectForName("settingsDialog");
  auto* properties = context->objectForName("propertiesDialog");
  auto* add = context->objectForName("addDialog");
  auto* backup = context->objectForName("backupDialog");
  auto* wizard = context->objectForName("saveWizardDialog");
  auto* remove = context->objectForName("removeDialog");
  auto* menu = context->objectForName("contextMenu");
  auto* controller = context->contextProperty("Backup").value<cy::BackupController*>();
  if (!settings || !properties || !add || !backup || !wizard || !remove || !menu || !controller)
    return fail("dialog fixture");
  const auto dir = qEnvironmentVariable("CHANGYOU_MOTION_DIR");
  auto shot = [&](const QString& name) {
    if (dir.isEmpty()) return true;
    QTest::qWait(320);
    const auto frame = grabFrame(window);
    return !frame.isNull() && frame.scaledToWidth(1000, Qt::SmoothTransformation)
                                  .save(QDir(dir).filePath(name + ".png"));
  };
  auto find = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  auto opened = [](QObject* dialog) {
    return QTest::qWaitFor([&]{ return dialog->property("opened").toBool(); });
  };
  auto escape = [&](QObject* dialog) {
    QTest::keyClick(window, Qt::Key_Escape);
    return QTest::qWaitFor([&]{ return !dialog->property("visible").toBool(); }, 1200);
  };
  const auto id = app.gameModel()->gameIdAt(0);
  auto edit = app.gameDetails(id);
  const auto title = QStringLiteral("夏日星空下的约定 · 君と見たあの夏の日の物語 ").repeated(5);
  edit["name"] = title;
  edit["id"] = id;
  app.saveGame(edit);
  if (app.gameDetails(id).value("name").toString() != title.trimmed()) return fail("long title");

  const auto initialBackup = app.autoBackup();
  if (!QTest::qWaitFor([&]{
        auto* button = find("nav-settings");
        return button && centerOf(button).y() < window->height();
      }) || !click(window, find("nav-settings")) || !opened(settings) || !shot("settings") ||
      !click(window, find("settings-rain")) || !app.blueAccent() || !shot("settings-blue") ||
      !click(window, find("settings-auto-backup")) || app.autoBackup() == initialBackup ||
      !click(window, find("settings-auto-backup")) || app.autoBackup() != initialBackup ||
      !click(window, find("settings-sunset")) || app.blueAccent() ||
      !escape(settings)) return fail("settings page");
  app.setSearchText("No matches - " + title);
  if (!shot("search-empty")) return fail("empty search");
  app.setSearchText("");
  app.setViewMode("favorites");
  if (!shot("favorites-empty")) return fail("empty favorites");
  app.setViewMode("all");
  app.pinGame(id);
  if (!shot("long-title")) return fail("game details");
  if (!QTest::qWaitFor([&]{
        auto* launch = find("cardLaunch-" + id);
        return launch && launch->mapToScene({0, launch->height()}).y() <= window->height() - 3;
      }, 700)) return fail("first-row launch button clipped");
  QTest::keyClick(window, Qt::Key_F10, Qt::ShiftModifier);
  if (!opened(menu) || !shot("menu") || !escape(menu)) return fail("game menu");
  if (!QMetaObject::invokeMethod(add, "openWithExe",
          Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(session.exe)))) ||
      !opened(add) || !QTest::qWaitFor([&]{ return !app.scanInProgress(); }) ||
      !shot("add") || !find("exe-candidates") || find("exe-candidates")->height() > 70 ||
      !click(window, find("add-advanced")) || !QTest::qWaitFor([&]{
        auto* args = find("add-args");
        return args && args->hasActiveFocus() && centerOf(args).y() < window->height() - 70;
      }) || !shot("add-advanced") || !escape(add)) return fail("add page");
  auto openFor = [&](QObject* dialog) {
    return QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QVariant(id))) &&
           opened(dialog);
  };
  if (!openFor(remove) || !shot("remove") || !escape(remove) ||
      app.totalGameCount() != 2) return fail("remove cancellation");
  if (!openFor(wizard) || !QTest::qWaitFor([&]{ return session.wizard.state() == "ready"; }) ||
      !shot("wizard") || !click(window, find("manualSaveTab")) || !shot("manual") ||
      !escape(wizard)) return fail("manual save page");

  app.setBlueAccent(true);
  auto backups = [&]{
    return QMetaObject::invokeMethod(backup, "openFor", Q_ARG(QVariant, QVariant(id)),
                                    Q_ARG(QVariant, QVariant(QString()))) && opened(backup) &&
      QTest::qWaitFor([&]{ return !controller->loading(); });
  };
  if (!backups() || backup->property("canBackup").toBool() ||
      !shot("no-path") || !escape(backup)) return fail("unconfigured backup");

  QVariantList paths;
  for (int i = 0; i < 16; ++i) {
    const auto folder = QDir(app.dataDir()).filePath(
        QStringLiteral("演示测试/长目录名-春天的来信/保存记录/%1").arg(i));
    if (!QDir().mkpath(folder)) return fail("test directory");
    QFile slot(folder + "/slot.sav");
    if (!slot.open(QIODevice::WriteOnly) || slot.write("demo") != 4) return fail("synthetic save");
    paths.append(folder);
  }
  if (!app.setSavePaths(id, paths) || !openFor(properties) ||
      !shot("properties") || !escape(properties)) return fail("properties page");
  if (!backups() || !backup->property("canBackup").toBool() ||
      !shot("empty-backups")) return fail("empty backup list");
  if (!QMetaObject::invokeMethod(backup, "createBackupNow") ||
      !waitForSession([&]{ return !controller->busy(); }) || controller->backups().size() != 1 ||
      !shot("backups")) return fail("create synthetic archive");
  const auto archive = controller->backups().first().toMap().value("id");
  if (!QMetaObject::invokeMethod(backup, "requestRestore", Q_ARG(QVariant, archive)) ||
      !shot("restore")) return fail("restore confirmation");
  auto* confirm = backup->findChild<QObject*>("restore-confirm");
  if (!confirm || !opened(confirm)) return fail("restore popup");
  const auto height = confirm->property("height").toReal();
  std::fprintf(stderr, "Restore height %.0f for 16 folders, window %d\n", height, window->height());
  if (height > window->height() - 24) return fail("restore actions beyond window");
  auto* targets = find("restore-targets");
  auto* submit = find("restore-submit");
  if (!targets || !submit || !QMetaObject::invokeMethod(targets, "positionViewAtEnd") ||
      !QTest::qWaitFor([&]{
        auto* last = find("restore-target-15");
        return last && last->mapToItem(targets, QPointF(0, last->height())).y() <= targets->height() + 1
            && last->mapToItem(targets, QPointF(0, last->height())).y() > 0;
      }) || targets->mapToScene({0, targets->height()}).y() >= submit->mapToScene({0, 0}).y() ||
      !shot("restore-end")) return fail("last target and fixed footer");
  if (!escape(confirm) || !backup->property("opened").toBool() ||
      !click(window, find("backup-delete-0"))) return fail("open delete");
  auto* deletion = backup->findChild<QObject*>("delete-confirm");
  if (!deletion || !opened(deletion) || !shot("delete") || !escape(deletion) || !escape(backup) ||
      app.runningGameCount() || controller->backups().size() != 1) return fail("safe dismissal");
  if (!QMetaObject::invokeMethod(backup, "openFor", Q_ARG(QVariant, QVariant(id)),
                                 Q_ARG(QVariant, archive)) ||
      !opened(backup)) return fail("backup opened from menu");
  if (!opened(confirm)) {
    qWarning() << "Pending restore:" << backup->property("pendingRestoreId")
               << backup->property("canBackup") << backup->property("errorText")
               << controller->loading() << controller->backups().size();
    return fail("delayed confirmation for menu selection");
  }
  if (!escape(confirm) || !escape(backup)) return fail("dismiss menu restore");
  app.pinGame(id);
  QTest::keyClick(window, Qt::Key_F10, Qt::ShiftModifier);
  auto* submenu = menu->findChild<QObject*>("restore-menu");
  // The Qt Quick popup may already be open while the ListView still
  // positions its delegates. Track the real hit point through that polish.
  auto hoverMenuItem = [&](const QString& name) {
    QPoint last(-1, -1);
    const bool ready = QTest::qWaitFor([&]{
      auto* item = find(name);
      if (!item || !item->isEnabled() || item->width() <= 0 || item->height() <= 0) return false;
      const auto pos = centerOf(item);
      if (!window->contentItem()->contains(pos)) return false;
      if (pos != last) {
        last = pos;
        QTest::mouseMove(window, pos);
        return false;
      }
      return item->property("hovered").toBool();
    }, 1700);
    if (!ready) {
      auto* item = find(name);
      qWarning() << "Menu hit test" << name << last << item << window->size()
                 << (item ? item->property("hoverEnabled") : QVariant())
                 << menu->property("currentIndex") << submenu->property("currentIndex");
    }
    return ready;
  };
  if (!opened(menu) || !submenu || !hoverMenuItem("open-restore-menu"))
    return fail("locate restore menu anchor");
  if (!opened(submenu)) return fail("pointer opens restore menu");
  // A just-created delegate exists before the menu ListView positions it.
  // Wait for two distinct hit areas, not a fixed wall-clock delay.
  if (!QTest::qWaitFor([&]{
        auto* option = find("restore-option-0");
        auto* browse = find("manage-backups");
        if (!option || !browse || controller->loading() || option->width() <= 0 ||
            option->height() <= 0 || !option->isEnabled()) return false;
        const auto pos = centerOf(option);
        return window->contentItem()->contains(pos) &&
               std::abs(pos.y() - centerOf(browse).y()) >= option->height() - 1;
      })) return fail("position archive menu entries");
  if (!hoverMenuItem("restore-option-0")) return fail("hover positioned restore entry");
  if (!shot("restore-menu") || !click(window, find("restore-option-0")) ||
      !opened(backup)) return fail("activate archive in live submenu");
  if (!opened(confirm)) return fail("show live archive confirmation");
  if (!QTest::qWaitFor([&]{
        return !menu->property("visible").toBool() && !submenu->property("visible").toBool();
      })) return fail("menu chain must be dismissed");
  if (!escape(confirm) || !escape(backup)) return fail("dismiss live archive confirmation");
  auto differentPaths = paths;
  std::swap(differentPaths[0], differentPaths[1]);
  if (!app.setSavePaths(id, differentPaths) || !backups() ||
      !QTest::qWaitFor([&]{ return find("backup-restore-0") != nullptr; }) ||
      find("backup-restore-0")->isEnabled() ||
      !QMetaObject::invokeMethod(backup, "requestRestore", Q_ARG(QVariant, archive)) ||
      backup->property("errorText").toString().isEmpty() || confirm->property("visible").toBool() ||
      !shot("restore-mismatch") || !escape(backup) || !app.setSavePaths(id, paths))
    return fail("mismatched paths must not open confirmation");
  if (!openFor(properties)) return fail("reopen editor");
  auto* field = find("property-name");
  if (!field || !field->setProperty("text", QStringLiteral("更名后继续定位"))) return fail("edit title");
  auto launchLocator = [&]{
    auto* locate = find("property-locate");
    return locate && QMetaObject::invokeMethod(locate, "click");
  };
  auto* prompt = properties->findChild<QObject*>("property-changes");
  auto* removeDraft = properties->findChild<QObject*>("remove-in-editor");
  if (!removeDraft || !click(window, find("property-remove")) || !opened(removeDraft) ||
      !removeDraft->property("hasDraft").toBool() || !shot("remove-draft") || !escape(removeDraft) ||
      app.totalGameCount() != 2) return fail("removal warns before discarding draft");
  if (!prompt || window->close() || !opened(prompt) || !escape(prompt) ||
      !properties->property("visible").toBool()) return fail("window close loses draft");
  if (!launchLocator() || !properties->property("visible").toBool() ||
      wizard->property("visible").toBool()) return fail("unsaved property edit lost on navigation");
  if (!opened(prompt) || !shot("changes") || !escape(prompt) ||
      field->property("text").toString() != QStringLiteral("更名后继续定位"))
    return fail("keep editing");
  app.lockSaves(id);
  if (!launchLocator() || !opened(prompt) || !click(window, find("save-continue")) ||
      wizard->property("visible").toBool() || !properties->property("visible").toBool() ||
      properties->property("errorText").toString().isEmpty() || !shot("edit-error"))
    return fail("reject navigation after a failed save");
  app.unlockSaves(id);
  if (!launchLocator() || !opened(prompt) || !click(window, find("save-continue")) ||
      !opened(wizard) || properties->property("visible").toBool() ||
      app.gameDetails(id).value("name").toString() != QStringLiteral("更名后继续定位") ||
      !escape(wizard)) return fail("persist before navigation");

  if (!openFor(properties) || !field->setProperty("text", QString()) ||
      !click(window, find("property-save")) || !find("property-error"))
    return fail("validation remains visible");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!opened(prompt) || !click(window, find("discard-changes")) ||
      properties->property("visible").toBool() ||
      app.gameDetails(id).value("name").toString() != QStringLiteral("更名后继续定位"))
    return fail("discard only after confirmation");
  auto invalid = app.gameDetails(id);
  invalid["executable"] = QDir(app.dataDir()).filePath("missing.exe");
  if (!app.saveGame(invalid)) return fail("missing test path");
  app.pinGame(id);
  if (!QTest::qWaitFor([&]{
        auto* cardButton = find("cardLaunch-" + id);
        auto* action = find("hero-launch");
        return cardButton && !cardButton->isEnabled() && action &&
               action->property("text").toString() == QStringLiteral("重新定位");
      }) || !shot("missing") || !click(window, find("hero-launch")) || !opened(properties) ||
      app.runningGameCount() || !escape(properties)) return fail("repair a missing executable");
  if (!openFor(remove) || !click(window, find("remove-confirm")) || app.totalGameCount() != 1 ||
      !QFile::exists(paths.first().toString() + "/slot.sav")) return fail("entry-only removal");
  app.removeGame(app.gameModel()->gameIdAt(0));
  if (app.totalGameCount() || !QTest::qWaitFor([&]{
        auto* action = find("empty-add");
        return action && action->width() > 0;
      }) || !shot("empty-library") || !click(window, find("empty-add")) ||
      !opened(add) || find("add-args") || !shot("add-empty") || !escape(add))
    return fail("empty library add and form reset");
  return 0;
}
// Exercise the monitor-removal fallback and a small work area as seen at
// high display scale, without changing the machine's display settings.
inline int compactPages(const Session& session) {
  auto* window = session.window;
  const auto primary = QGuiApplication::primaryScreen()->availableGeometry();
  if (session.app.workAreaAt(999999, 999999) != primary) return fail("missing monitor");
  session.app.saveWindowGeometry(999999, 999999, 4096, 2160);
  const QVariant saved(session.app.windowGeometry());
  const QVariant area(QRect(0, 0, 960, 540));
  if (!QMetaObject::invokeMethod(window, "fitWindow", Q_ARG(QVariant, saved), Q_ARG(QVariant, area)) ||
      !QTest::qWaitFor([&]{
        return window->size() == QSize(960, 540) && !window->property("normalX").toInt() &&
               !window->property("normalY").toInt();
      })) return fail("fit small work area");
  return pages(session);
}
}  // namespace interaction
