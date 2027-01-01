#pragma once

#include <chrono>
#include <memory>
#include <mutex>
#include <vector>

#include <QEventLoop>
#include <QPainter>
#include <QTimer>
#include <QQuickPaintedItem>

#include "MotionSmoke.h"

namespace interaction {
// Scene captures omit the Windows cursor. This non-interactive marker follows
// the same Qt Test coordinates, including a ring during clicks.
class PointerMarker final : public QQuickPaintedItem {
 public:
  explicit PointerMarker(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setSize({64, 64});
    setZ(10000);
    setAcceptedMouseButtons(Qt::NoButton);
  }

  void pointAt(QPoint position, bool pressed) {
    setPosition(position - QPoint(29, 29));
    if (pressed_ != pressed) {
      pressed_ = pressed;
      update();
    }
  }

  void paint(QPainter* painter) override {
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(29, 29);
    if (pressed_) {
      painter->setPen(QPen(QColor("#973759"), 2));
      painter->setBrush(QColor(241, 130, 161, 85));
      painter->drawEllipse(QPoint(0, 0), 22, 22);
    }
    painter->setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(QColor("#302D45"));
    painter->drawPolygon(QPolygon{{0, 0}, {1, 21}, {6, 16}, {10, 25},
                                  {14, 23}, {10, 14}, {18, 14}});
  }

 private:
  bool pressed_ = false;
};

// A local measurement, not a CI threshold. Measure swaps directly on the
// render thread without recording frames or throttling the GUI event loop.
inline int measureTheme(const Session& session, QQuickItem* rain, QQuickItem* sunset) {
  using Clock = std::chrono::steady_clock;
  struct Trace {
    std::mutex guard;
    std::vector<Clock::time_point> swaps;
  };
  auto* window = session.window;
  auto* theme = qmlEngine(window)->singletonInstance<QObject*>("ChangYou", "Theme");
  const int ms = theme ? theme->property("sceneMs").toInt() : 0;
  if (ms <= 0) return fail("theme duration");
  for (int i = 0; i < 6; ++i) {
    auto trace = std::make_shared<Trace>();
    trace->swaps.reserve(128);
    const auto connection = QObject::connect(window, &QQuickWindow::frameSwapped, window,
        [trace]{
          const auto now = Clock::now();
          std::scoped_lock lock(trace->guard);
          trace->swaps.push_back(now);
        }, Qt::DirectConnection);
    const auto start = Clock::now();
    const auto end = start + std::chrono::milliseconds(ms);
    const bool toRain = i % 2 == 0;
    const bool clicked = click(window, toRain ? rain : sunset);
    QEventLoop loop;
    QTimer::singleShot(ms + 250, &loop, &QEventLoop::quit);
    loop.exec();
    QObject::disconnect(connection);
    if (!clicked || session.app.blueAccent() != toRain ||
        theme->property("rainMix").toReal() != (toRain ? 1.0 : 0.0))
      return fail("incomplete theme switch");

    std::vector<double> gaps;
    auto last = start;
    std::scoped_lock lock(trace->guard);
    for (const auto& stamp : trace->swaps) {
      if (stamp < start || stamp > end) continue;
      gaps.push_back(std::chrono::duration<double, std::milli>(stamp - last).count());
      last = stamp;
    }
    const auto frames = gaps.size();
    if (!frames) return fail("no frame swaps");
    // Include both boundary gaps so a delayed first or last frame is visible.
    gaps.push_back(std::chrono::duration<double, std::milli>(end - last).count());
    std::sort(gaps.begin(), gaps.end());
    const auto p95 = gaps[(gaps.size() * 95 - 1) / 100];
    std::fprintf(stderr, "Theme run=%d dpr=%.2f ms=%d swaps=%zu rate=%.1f p95=%.2f max=%.2f\n",
                 i + 1, window->devicePixelRatio(), ms, frames, 1000.0 * frames / ms,
                 p95, gaps.back());
  }
  return 0;
}

// Optional local documentation capture. Only the disposable TestGame library
// is used. Record actual frame times so encoding never speeds up a slow run.
inline int captureTour(const Session& session) {
  const auto output = qEnvironmentVariable("CHANGYOU_MOTION_DIR");
  const QDir dir(output);
  const bool measure = QCoreApplication::arguments().contains("--timings-only");
  if (!measure && (output.isEmpty() || !dir.exists() || !dir.isEmpty()))
    return fail("empty capture directory");
  auto* window = session.window;
  auto& app = session.app;
  window->resize(1280, 800);
  QTest::qWait(800);
  auto find = [&](const QString& name) { return visibleItem(window->contentItem(), name); };
  const auto a = app.gameModel()->gameIdAt(0);
  const auto b = app.gameModel()->gameIdAt(1);
  auto* cardA = find("gameCard-" + a);
  auto* cardB = find("gameCard-" + b);
  auto* rain = find("theme-rain");
  auto* sunset = find("theme-sunset");
  if (!cardA || !cardB || !rain || !sunset) return fail("tour layout");

  if (measure) return measureTheme(session, rain, sunset);

  PointerMarker marker(window->contentItem());
  const auto idle = QPoint(195, 412);
  QPoint pos = idle;
  QElapsedTimer clock;
  clock.start();
  int frame = 0;
  bool click = false;
  bool saved = true;
  auto glide = [&](QPoint target, int ms) {
    const auto start = pos;
    const auto begin = clock.elapsed();
    do {
      const auto now = clock.elapsed();
      const double t = std::min(1.0, double(now - begin) / ms);
      pos = start + (target - start) * (t * t * (3 - 2 * t));
      if (target != start) QTest::mouseMove(window, pos);
      marker.pointAt(pos, click);
      const auto image = grabFrame(window).scaledToWidth(960, Qt::SmoothTransformation);
      const auto name = QStringLiteral("%1-%2.png").arg(++frame, 4, 10, QChar('0')).arg(now);
      if (image.isNull() || !image.save(dir.filePath(name), "PNG", 100)) saved = false;
      QTest::qWait(std::max(1, 50 - int(clock.elapsed() - now)));
    } while (clock.elapsed() < begin + ms);
    pos = target;
    if (target != start) QTest::mouseMove(window, pos);
  };
  auto hold = [&](int ms) { glide(pos, ms); };
  auto tap = [&] {
    click = true;
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, pos);
    hold(140);
    click = false;
  };

  QTest::mouseMove(window, idle);
  hold(450);
  glide(centerOf(rain), 400);
  tap();
  hold(700);
  if (!app.blueAccent()) return fail("tour rain");
  glide(centerOf(cardA), 410);
  hold(850);
  if (app.heroGameId() != a || !app.pinnedGameId().isEmpty()) return fail("tour preview");
  glide(idle, 300);
  hold(700);
  if (!app.heroGameId().isEmpty()) return fail("tour default");
  glide(centerOf(cardB), 430);
  tap();
  hold(680);
  glide(centerOf(cardA), 310);
  hold(800);
  if (app.heroGameId() != a || app.pinnedGameId() != b) return fail("tour pin");
  glide(idle, 330);
  hold(780);
  if (app.heroGameId() != b) return fail("tour return to pin");
  QTest::keyClick(window, Qt::Key_Escape);
  hold(570);
  glide(centerOf(sunset), 330);
  tap();
  hold(520);
  glide(idle, 390);
  hold(400);
  if (!saved || app.blueAccent() || !app.heroGameId().isEmpty() || app.runningGameCount())
    return fail("tour completion");
  std::fprintf(stderr, "Captured %d frames in %lld ms\n", frame,
               static_cast<long long>(clock.elapsed()));
  return 0;
}
}  // namespace interaction
