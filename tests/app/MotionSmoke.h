#pragma once

#include <algorithm>
#include <QElapsedTimer>
#include <QImage>
#include <QQuickItemGrabResult>
#include <QSignalSpy>

#include "InteractionSmoke.h"

namespace interaction {
inline QPoint centerOf(QQuickItem* item) {
  return item->mapToScene(item->boundingRect().center()).toPoint();
}

inline int hero(const Session& session) {
  auto* window = session.window;
  auto& app = session.app;
  const auto a = app.gameModel()->gameIdAt(0);
  const auto b = app.gameModel()->gameIdAt(1);
  auto find = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  if (!QTest::qWaitFor([&]{ return find("gameCard-" + a) && find("gameCard-" + b); }))
    return fail("two visible cards");
  // The first exposed native frame can still have the pre-resize layout.
  // Read hit targets from the live delegates after the hover settles.
  const auto first = [&]{ return centerOf(find("gameCard-" + a)); };
  const auto second = [&]{ return centerOf(find("gameCard-" + b)); };
  if (!find("nav-recent")) return fail("navigation target");
  const auto rail = centerOf(find("nav-recent"));
  auto move = [&](QPoint pos) { QTest::mouseMove(window, pos); };
  auto shows = [&](const QString& id) {
    return QTest::qWaitFor([&]{ return app.heroGameId() == id; }, 1200);
  };
  move(rail);
  move(first());
  QTest::qWait(55);
  if (!app.heroGameId().isEmpty()) return fail("hover intent delay");
  if (!shows(a) || !app.pinnedGameId().isEmpty()) return fail("unlocked preview");
  QTest::keyClick(window, Qt::Key_Return);
  QTest::keyClick(window, Qt::Key_Space);
  if (app.runningGameCount() || app.gameCopy(a).launchCount)
    return fail("pointer-only preview must not launch");
  const auto gap = (first() + second()) / 2;
  for (auto* tile : {find("gameCard-" + a), find("gameCard-" + b)}) {
    if (tile->contains(tile->mapFromScene(gap))) return fail("expected empty gap");
  }
  move(gap);
  QTest::qWait(70);
  if (app.heroGameId() != a) return fail("short gap should not flicker");
  if (!shows({})) return fail("leave card for whitespace restores default");
  move(second());
  if (!shows(b)) return fail("preview second card");
  auto* gear = find("gamePropertiesButton");
  if (!gear) return fail("hovered card has properties button");
  move(centerOf(gear));
  QTest::qWait(300);
  if (app.heroGameId() != b) return fail("gear remains part of its card");
  move(rail);
  if (!shows({})) return fail("leave for sidebar restores default");

  // A child action must not accidentally convert a preview into a pin.
  move(first());
  if (!shows(a) || !click(window, find("gamePropertiesButton")))
    return fail("open properties on a preview");
  auto* properties = qmlContext(window)->objectForName("propertiesDialog");
  if (!properties || !QTest::qWaitFor([&]{ return properties->property("opened").toBool(); }))
    return fail("preview properties visible");
  QTest::keyClick(window, Qt::Key_Escape);
  move(rail);
  if (!shows({}) || !app.pinnedGameId().isEmpty()) return fail("gear inadvertently pinned a game");

  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, first());
  if (app.pinnedGameId() != a) return fail("left click pins immediately");
  move(second());
  if (!shows(b) || app.pinnedGameId() != a) return fail("preview over pin");
  move(gap);
  if (!shows(a)) return fail("whitespace restores pinned card");
  move(second());
  if (!shows(b)) return fail("re-enter preview");
  move(rail);
  if (!shows(a)) return fail("leave grid restores pin");
  move(second());
  QTest::qWait(45);
  move(rail);
  QTest::qWait(340);
  if (app.heroGameId() != a) return fail("cancel fast pass");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!shows({}) || !app.pinnedGameId().isEmpty()) return fail("Escape clears pin");
  move(first());
  QTest::keyClick(window, Qt::Key_Escape);
  QTest::qWait(300);
  if (!app.heroGameId().isEmpty()) return fail("Escape cancels pending hover");
  move(rail);
  move(first());
  if (!shows(a)) return fail("preview before filtering");
  app.setSearchText("no match");
  if (!shows({})) return fail("removed delegate releases preview");
  move(rail);
  app.setSearchText("");
  if (!QTest::qWaitFor([&]{ return find("gameCard-" + a) != nullptr; }))
    return fail("restore filtered cards");
  move(first());
  if (!shows(a)) return fail("preview after filter");
  QEvent leave(QEvent::Leave);
  QCoreApplication::sendEvent(window, &leave);
  if (!shows({})) return fail("leaving the window restores default");

  auto* panel = qmlContext(window)->objectForName("heroPanel");
  const auto showsArt = [&](const QString& id) {
    const auto relative = QString::fromStdString(app.gameCopy(id).heroPath);
    if (!panel || relative.isEmpty()) return false;
    const auto expected = QUrl::fromLocalFile(QDir(app.dataDir()).filePath(relative));
    return QTest::qWaitFor([&]{
      auto* front = panel->property("frontLayer").value<QObject*>();
      return front && front->property("source").toUrl() == expected &&
             front->property("opacity").toReal() > .99;
    });
  };
  app.previewGame(a);
  if (!showsArt(a)) return fail("load first artwork");
  app.previewGame(b);
  app.previewGame(a);
  if (!showsArt(a)) return fail("cancel stale artwork");
  app.previewGame(b);
  if (!showsArt(b)) return fail("load second artwork");
  // Capture the first frame of the outgoing game page, before it fades out.
  QTest::qWait(300);
  auto* title = find("heroGameTitle");
  if (!title) return fail("visible game title");
  const auto name = title->property("text").toString();
  app.leaveLibrary();
  if (title->property("text").toString() != name) return fail("outgoing title changed");
  return app.runningGameCount() == 0 ? 0 : fail("preview must not launch");
}

inline int navigation(const Session& session) {
  auto* window = session.window;
  auto& app = session.app;
  auto* menu = qmlContext(window)->objectForName("contextMenu");
  auto* grid = qmlContext(window)->objectForName("grid");
  const auto a = app.gameModel()->gameIdAt(0);
  const auto b = app.gameModel()->gameIdAt(1);
  const auto last = app.gameModel()->gameIdAt(app.totalGameCount() - 1);
  auto tile = [&](const QString& id) { return visibleItem(window->contentItem(), "gameCard-" + id); };
  if (!grid || !menu || !QTest::qWaitFor([&]{ return tile(a) && tile(b); }))
    return fail("menu fixture");
  QTest::mouseMove(window, QPoint(10, 80));
  app.pinGame(a);
  QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, centerOf(tile(b)));
  if (!QTest::qWaitFor([&]{ return menu->property("opened").toBool(); }))
    return fail("open second card menu");
  QTest::mouseMove(window, QPoint(10, 80));
  QTest::qWait(330);
  const bool held = app.heroGameId() == b && app.pinnedGameId() == a;
  QTest::keyClick(window, Qt::Key_Escape);
  if (!QTest::qWaitFor([&]{ return !menu->property("visible").toBool() &&
                                    app.heroGameId() == a && app.pinnedGameId() == a; }))
    return fail("closing menu restores pin");

  // Position a card that was offscreen, then click at its actual scene position.
  if (!QMetaObject::invokeMethod(grid, "selectGame", Q_ARG(QVariant, QVariant(last))) ||
      !QTest::qWaitFor([&]{ return tile(last) && window->contentItem()->contains(centerOf(tile(last))); }))
    return fail("scroll last card into view");
  if (!click(window, tile(last))) return fail("click scrolled card");
  QTest::qWait(300);
  const bool scrolledPin = app.pinnedGameId() == last;
  app.clearPin();
  QTest::keyClick(window, Qt::Key_Left);
  if (!QTest::qWaitFor([&]{ return app.heroGameId() == a; }))
    return fail("keyboard focus without pin");
  QTest::keyClick(window, Qt::Key_Right);
  if (app.heroGameId() != b) return fail("arrow navigation");
  // Scroll a full viewport under an idle mouse. Wait past both pointer timers.
  QTest::qWait(400);
  const auto chosen = grid->property("keyboardTarget").toString();
  if (app.heroGameId() != b || chosen != b) return fail("stationary pointer stole keyboard selection");
  QTest::keyClick(window, Qt::Key_Space);
  const bool space = app.runningGameCount() == 1 && app.gameCopy(b).launchCount == 1;
  if (!QTest::qWaitFor([&]{ return !app.runningGameCount(); })) return fail("finish TestGame");

  // A small physical move within the same tile should resume pointer previews.
  if (!tile(a) || !tile(b)) return fail("first row after navigation");
  const auto point = centerOf(tile(a));
  QTest::mouseMove(window, point);
  if (!QTest::qWaitFor([&]{ return app.heroGameId() == a; }, 1200))
    return fail("resume mouse after launch");
  QTest::keyClick(window, Qt::Key_Right);
  if (app.heroGameId() != b) return fail("navigate with pointer over first tile");
  QTest::mouseMove(window, point + QPoint(3, 0));
  if (!QTest::qWaitFor([&]{ return app.heroGameId() == a; }, 1200) ||
      !grid->property("keyboardTarget").toString().isEmpty())
    return fail("physical movement within a tile resumes preview only");
  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
  QTest::mouseMove(window, QPoint(10, 80));
  if (app.pinnedGameId() != a) return fail("pin for keyboard menu");
  QTest::keyClick(window, Qt::Key_Menu);
  if (!QTest::qWaitFor([&]{ return menu->property("opened").toBool(); }, 900) ||
      menu->property("gameId").toString() != a) return fail("Menu key for pinned game");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!QTest::qWaitFor([&]{ return !menu->property("visible").toBool(); }))
    return fail("close keyboard menu");

  QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
  QTest::keyClick(window, Qt::Key_Space);
  QTest::keyClick(window, Qt::Key_Return);
  if (app.runningGameCount() || app.gameCopy(a).launchCount)
    return fail("typing into search must not launch");
  std::fprintf(stderr, "Menu held=%d scrolled pin=%d keyboard launch=%d\n", held, scrolledPin, space);
  if (!held) return fail("menu holds target without replacing pin");
  if (!scrolledPin) return fail("wrong click mapping after scroll");
  if (!space) return fail("launch keyboard selection with Space");
  QTest::keyClick(window, Qt::Key_Escape);
  if (!QTest::qWaitFor([&]{ return tile(a) && tile(b); })) return fail("cards after search");
  QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, centerOf(tile(a)));
  if (app.pinnedGameId() != a || app.gameCopy(a).launchCount != 1 ||
      app.gameCopy(b).launchCount != 1) return fail("double click launches only its own card");
  return QTest::qWaitFor([&]{ return !app.runningGameCount(); }) ? 0 : fail("finish double click");
}

// A synchronous swap-chain readback can stall the D3D11 render thread for
// about a second on some adapters. Capture the scene on the next frame so
// the animation being measured can continue while we wait.
inline QImage grabFrame(QQuickWindow* window) {
  const auto result = window->contentItem()->grabToImage();
  if (!result) return {};
  QSignalSpy ready(result.data(), &QQuickItemGrabResult::ready);
  if (result->image().isNull() && !ready.wait(3000)) return {};
  return result->image();
}

// Sample a blank patch of the control, avoiding its text, badge and focus ring.
inline int grayAt(const QImage& image, const QQuickWindow* window, const QPointF& point) {
  // Offscreen grabs can be untagged at fractional scale factors. Map the
  // scene to the actual captured pixels, independently of metadata.
  const QPoint pixel(qRound(point.x() * image.width() / window->width()),
                     qRound(point.y() * image.height() / window->height()));
  return image.valid(pixel) ? qGray(image.pixel(pixel)) : -1;
}

inline int sidebar(const Session& session) {
  auto* window = session.window;
  auto item = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  const auto away = QPoint(5, window->height() / 2);
  bool ok = true;
  for (const auto* key : {"nav-recent", "nav-favorites", "nav-settings"}) {
    auto* button = item(key);
    if (!button) return fail("sidebar button");
    QTest::mouseMove(window, away);
    QTest::qWait(180);
    const auto sample = button->mapToScene(QPointF(button->width() * .75, button->height() / 2));
    const auto initial = grabFrame(window);
    const auto rest = grayAt(initial, window, sample);
    if (rest < 0) return fail("sidebar capture");
    int low = rest, high = rest;
    for (bool inside : {true, false}) {
      QTest::mouseMove(window, inside ? centerOf(button) : away);
      QElapsedTimer clock;
      clock.start();
      do {
        QTest::qWait(10);
        if (button->property("hovered").toBool() != inside)
          return fail("unstable hover state");
        const auto level = grayAt(grabFrame(window), window, sample);
        low = std::min(low, level);
        high = std::max(high, level);
      } while (clock.elapsed() < 190);
    }
    std::fprintf(stderr, "%s rest=%d range=%d..%d\n", key, rest, low, high);
    if (low < rest - 12 || high > rest + 12 || high - low < 2) ok = false;
  }
  return ok ? 0 : fail("sidebar hover luminance spike");
}

// Inspect only the illustrated part at the right of the default page.
inline int artLevel(const QImage& image, QQuickItem* panel) {
  int sum = 0;
  for (int x = 65; x <= 90; x += 5)
    for (int y = 20; y <= 80; y += 10)
      sum += grayAt(image, panel->window(), panel->mapToScene(
          QPointF(panel->width() * x / 100, panel->height() * y / 100)));
  return sum / 42;
}

inline int theme(const Session& session) {
  auto* window = session.window;
  auto& app = session.app;
  auto* palette = qmlEngine(window)->singletonInstance<QObject*>("ChangYou", "Theme");
  auto* panel = qobject_cast<QQuickItem*>(qmlContext(window)->objectForName("heroPanel"));
  auto* rain = visibleItem(window->contentItem(), "theme-rain");
  auto* sunset = visibleItem(window->contentItem(), "theme-sunset");
  if (!palette || !panel || !rain || !sunset) return fail("scene controls");
  const auto background = [&](const QString& name) -> QObject* {
    auto* button = visibleItem(window->contentItem(), name);
    return button ? button->property("background").value<QObject*>() : nullptr;
  };
  auto* add = background("nav-add");
  auto* launch = background("cardLaunch-" + app.gameModel()->gameIdAt(0));
  if (!add || !launch) return fail("themed buttons");
  const auto dir = qEnvironmentVariable("CHANGYOU_MOTION_DIR");
  const auto color = [&]{ return palette->property("accentStrong").value<QColor>(); };
  // The software scene graph cannot render all MultiEffect shaders. Check
  // layer coverage as well as output pixels on both rendering backends.
  auto* base = panel->findChild<QQuickItem*>("scene-sunset");
  auto* overlay = panel->findChild<QQuickItem*>("scene-rain");
  auto ready = [&]{
    return base->property("ready").toBool() && overlay->property("ready").toBool();
  };
  if (!base || !overlay || !QTest::qWaitFor(ready, 5000)) return fail("load both theme images");
  auto covered = [&]{
    return ready() && ((base->isVisible() && base->opacity() == 1) ||
                       (overlay->isVisible() && overlay->opacity() == 1));
  };
  if (!covered() || overlay->opacity() != 0) return fail("initial sunset artwork");
  const auto start = color();
  const auto pinkLevel = artLevel(grabFrame(window), panel);
  if (!click(window, rain) || !app.blueAccent()) return fail("choose rain");
  const QColor blue("#285C97");
  bool intermediate = false, artBlend = false;
  int peak = 0, drift = 0;
  QImage peakFrame;
  QElapsedTimer clock;
  clock.start();
  do {
    if (!covered()) return fail("uncovered theme frame");
    if (overlay->opacity() > 0 && overlay->opacity() < 1) artBlend = true;
    const auto shade = color();
    if (shade != start && shade != blue) intermediate = true;
    for (auto* control : {add, launch}) {
      const auto fill = control->property("color").value<QColor>();
      drift = std::max({drift, std::abs(fill.red() - shade.red()),
                       std::abs(fill.green() - shade.green()),
                       std::abs(fill.blue() - shade.blue())});
    }
    const auto frame = grabFrame(window);
    const auto level = artLevel(frame, panel);
    if (level < 0) return fail("theme frame");
    if (level > peak) {
      peakFrame = frame;
      peak = level;
    }
    QTest::qWait(10);
  } while (clock.elapsed() < 650);
  const auto rainLevel = artLevel(grabFrame(window), panel);
  if (!dir.isEmpty()) peakFrame.save(QDir(dir).filePath("brightest.png"));
  std::fprintf(stderr, "Theme gray: sunset=%d peak=%d rain=%d paletteBlend=%d\n",
               pinkLevel, peak, rainLevel, intermediate);
  std::fprintf(stderr, "Maximum button channel drift: %d\n", drift);
  if (pinkLevel < 0 || rainLevel < 0) return fail("theme capture");
  if (peak > std::max(pinkLevel, rainLevel) + 6) return fail("flash while loading theme");
  if (!artBlend || overlay->opacity() != 1) return fail("continuous artwork transition");
  if (drift > 4) return fail("buttons lag behind theme");
  if (!intermediate || color() != blue) return fail("continuous palette");
  auto noFlash = [&](int duration) {
    clock.restart();
    do {
      if (!covered()) return false;
      const auto level = artLevel(grabFrame(window), panel);
      if (level > std::max(pinkLevel, rainLevel) + 6 ||
          level < std::min(pinkLevel, rainLevel) - 6) return false;
      QTest::qWait(12);
    } while (clock.elapsed() < duration);
    return true;
  };
  if (!click(window, sunset) || !noFlash(100) ||
      !click(window, rain) || !noFlash(85) ||
      !click(window, sunset) || !noFlash(540))
    return fail("rapid theme reversal");
  if (app.blueAccent() || color() != start ||
      std::abs(artLevel(grabFrame(window), panel) - pinkLevel) > 3)
    return fail("last theme request wins");

  // Settings changes use the same path even while a game is pinned.
  const auto pinned = app.gameModel()->gameIdAt(0);
  app.pinGame(pinned);
  palette->setProperty("reducedMotion", true);
  app.setBlueAccent(true);
  QTest::qWait(260);
  if (app.pinnedGameId() != pinned || color() != blue ||
      palette->property("hoverMs").toInt() != 0) return fail("reduced motion with pin");
  app.clearPin();
  QTest::qWait(300);
  if (std::abs(artLevel(grabFrame(window), panel) - rainLevel) > 3)
    return fail("return to rain artwork after pin");
  return 0;
}
}  // namespace interaction
