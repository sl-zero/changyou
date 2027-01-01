#include <QDebug>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QWindow>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <dwmapi.h>
#include <windows.h>

#include "app/AppController.h"
#include "app/BackupController.h"
#include "app/QmlBindings.h"
#include "app/SaveWizardController.h"

#ifdef CHANGYOU_UI_SMOKE
#include "ThemeSmoke.h"
#include "SessionSmoke.h"
#include "InteractionSmoke.h"
#include "MotionSmoke.h"
#include "InteractionCapture.h"
#include "PageSmoke.h"
#include "ModelSmoke.h"
#endif

namespace {

// Frameless Qt windows lose the non-client frame that DWM uses for its drop
// shadow. Extending a 1px frame is enough to get the system shadow without
// changing the client layout. Windows 11 additionally rounds the native
// window; disable that while maximized so no corner gap shows.
void applyFramelessWindowChrome(QQuickWindow* window) {
  if (window == nullptr) return;
  const HWND hwnd = reinterpret_cast<HWND>(window->winId());
  if (hwnd == nullptr) return;

  const bool maximized = window->visibility() == QWindow::Maximized ||
                         window->visibility() == QWindow::FullScreen;
  MARGINS margins{};
  margins.cxLeftWidth = maximized ? 0 : 1;
  margins.cxRightWidth = maximized ? 0 : 1;
  margins.cyTopHeight = maximized ? 0 : 1;
  margins.cyBottomHeight = maximized ? 0 : 1;
  DwmExtendFrameIntoClientArea(hwnd, &margins);

  // DWMWA_WINDOW_CORNER_PREFERENCE is Windows 11-only; DWM ignores the call
  // on Windows 10. 1 = don't round, 2 = round.
  const int cornerPreference = maximized ? 1 : 2;
  DwmSetWindowAttribute(hwnd, 33, &cornerPreference,
                        sizeof(cornerPreference));
  SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                   SWP_FRAMECHANGED);
}

}  // namespace

int main(int argc, char** argv) {
  // Fractional display scales (125%, 150%) must stay fractional so the
  // 1080x680 logical minimum still fits and text is not snapped to 1x/2x.
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
      Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
  QGuiApplication app(argc, argv);
  // Keep the runtime metadata, the Settings dialog version and the release tag
  // on the same 0.1.0 value.
  QCoreApplication::setApplicationName(QStringLiteral("ChangYou"));
  QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
  QCoreApplication::setOrganizationName(QStringLiteral("ChangYou"));
  QGuiApplication::setApplicationDisplayName(QStringLiteral("畅游"));
  // The .ico is registered in the qrc for the window/taskbar icon and is also
  // embedded in the exe by changyou.rc. The tray keeps using logo-emblem.
  QGuiApplication::setWindowIcon(
      QIcon(QStringLiteral(":/assets/icons/changyou.ico")));

  // The frameless UI customizes control backgrounds/content items, which the
  // native Windows style does not support. Basic keeps custom styling
  // portable and avoids per-control warnings.
  QQuickStyle::setStyle(QStringLiteral("Basic"));

#ifdef CHANGYOU_UI_SMOKE
  if (app.arguments().contains("--library-smoke")) return runInteractionSmoke(interaction::library, 1);
  if (app.arguments().contains("--discovery-smoke")) return runInteractionSmoke(interaction::discovery, 0);
  if (app.arguments().contains("--hero-smoke")) return runInteractionSmoke(interaction::hero, 2, true);
  if (app.arguments().contains("--navigation-smoke")) return runInteractionSmoke(interaction::navigation, 12);
  if (app.arguments().contains("--sidebar-smoke")) return runInteractionSmoke(interaction::sidebar, 2);
  if (app.arguments().contains("--theme-smoke")) return runInteractionSmoke(interaction::theme, 2);
  if (app.arguments().contains("--model-smoke")) return runInteractionSmoke(interaction::model, 2, true);
  if (app.arguments().contains("--compact-smoke")) return runInteractionSmoke(interaction::compactPages, 2, true);
  if (app.arguments().contains("--pages-smoke")) return runInteractionSmoke(interaction::pages, 2, true);
  if (app.arguments().contains("--tour-smoke")) return runInteractionSmoke(interaction::captureTour, 6, true);
  if (app.arguments().contains("--listing-smoke")) return runListingSmoke();
  if (app.arguments().contains("--queue-smoke")) return runQueueSmoke();
  if (app.arguments().contains("--rollback-smoke")) return runRollbackSmoke();
  if (app.arguments().contains("--session-smoke")) return runSessionSmoke();
#endif

  // Declared before the engine so the controllers outlive it. Destruction is
  // reverse order: the engine goes first, then the wizard/backup controllers,
  // then the library.
  cy::AppController controller;
  cy::SaveWizardController saveWizard(&controller);
  cy::BackupController backup(&controller);
  QQmlApplicationEngine engine;
  cy::bindControllers(engine, controller, saveWizard, backup);

  const cy::VoidResult initialized = controller.initialize();
  if (!initialized.ok) {
    qWarning() << "AppController::initialize failed:"
               << QString::fromStdString(initialized.error);
  }

#ifdef CHANGYOU_UI_SMOKE
  const bool smoke = qEnvironmentVariableIsSet("CHANGYOU_CAPTURE_DIR");
  if (smoke) {
    if (!initialized.ok || qEnvironmentVariableIsEmpty("CHANGYOU_DATA_DIR")) return 2;
    smokeSetup(engine);
    controller.setBlueAccent(false);
  }
#endif
  engine.loadFromModule("ChangYou", "Main");
  if (engine.rootObjects().isEmpty()) return -1;

  // Native DWM chrome only makes sense on a real Windows window; the
  // offscreen platform used by smoke tests has no HWND to decorate.
  if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
    if (auto* window =
            qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst())) {
      applyFramelessWindowChrome(window);
      QObject::connect(window, &QWindow::visibilityChanged, window,
                       [window]() { applyFramelessWindowChrome(window); });
    }
  }
#ifdef CHANGYOU_UI_SMOKE
  if (smoke) {
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (!window) return 3;
    captureThemes(window, controller);
  }
#endif
  return app.exec();
}
