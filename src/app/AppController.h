#pragma once

#include <QObject>
#include <QRect>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <map>
#include <memory>
#include <thread>

#include "app/GameListModel.h"
#include "app/HeroState.h"
#include "core/Result.h"
#include "core/SettingsStore.h"
#include "core/Types.h"

namespace cy {

class CoverService;
class GameLibrary;

// Owns the application state shared with QML. Exposed to the engine as the
// "App" context property before Main.qml is loaded.
class AppController : public QObject {
  Q_OBJECT
  Q_PROPERTY(cy::GameListModel* gameModel READ gameModel CONSTANT)
  Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
  // Current hero game: hover preview first, otherwise the pinned game.
  Q_PROPERTY(QString heroGameId READ heroGameId NOTIFY heroChanged)
  // Pinned game only. Keyboard launch (Enter) uses this even while another
  // card is being previewed.
  Q_PROPERTY(QString pinnedGameId READ pinnedGameId NOTIFY heroChanged)
  // Library view state mirrored from GameListModel for QML bindings.
  Q_PROPERTY(QString viewMode READ viewMode NOTIFY viewModeChanged)
  Q_PROPERTY(QString sortMode READ sortMode NOTIFY sortModeChanged)
  Q_PROPERTY(QString searchText READ searchText NOTIFY searchTextChanged)
  // Library totals ignore the active view/search filter so the empty-state
  // copy and the hero count card can tell "no games" from "no matches".
  Q_PROPERTY(int totalGameCount READ totalGameCount NOTIFY countsChanged)
  Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY countsChanged)
  // Number of games with a live process watcher; Main uses it to hide to the
  // tray instead of quitting.
  Q_PROPERTY(int runningGameCount READ runningGameCount
                 NOTIFY runningGameCountChanged)
  // True when the Windows client-area animation setting is disabled. QML
  // collapses positional animations to zero duration. Re-read when the
  // Settings dialog opens (refreshReducedMotion) so a system change is picked
  // up without restarting.
  Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY reducedMotionChanged)
  // Folder scans run on a worker thread; QML shows a spinner and can cancel.
  Q_PROPERTY(bool scanInProgress READ scanInProgress
                 NOTIFY scanInProgressChanged)
  // Persisted window geometry read once at startup; empty when settings.json
  // is missing or corrupt. QML applies it to the frameless root window.
  Q_PROPERTY(QVariantMap windowGeometry READ windowGeometry CONSTANT)
  // Number of archives kept per game after a backup/restore. 0 means unlimited.
  Q_PROPERTY(int backupRetention READ backupRetention
                 NOTIFY backupRetentionChanged)
  // false = sakura pink, true = light blue. Persisted in settings.json.
  Q_PROPERTY(bool autoBackup READ autoBackup NOTIFY autoBackupChanged)
  Q_PROPERTY(bool blueAccent READ blueAccent NOTIFY blueAccentChanged)

 public:
  explicit AppController(QObject* parent = nullptr);
  ~AppController() override;

  VoidResult initialize();
  GameListModel* gameModel();
  QString dataDir() const;

  QString heroGameId() const;
  QString pinnedGameId() const;

  // Hero transitions. Every change emits heroChanged so QML bindings follow
  // the state machine in HeroState.
  Q_INVOKABLE void previewGame(const QString& id);
  Q_INVOKABLE void pinGame(const QString& id);
  Q_INVOKABLE void clearPin();
  Q_INVOKABLE void leaveLibrary();

  QString viewMode() const;
  QString sortMode() const;
  QString searchText() const;
  int totalGameCount() const;
  int favoriteCount() const;
  int runningGameCount() const;
  bool reducedMotion() const;
  bool scanInProgress() const;
  QVariantMap windowGeometry() const;
  int backupRetention() const;
  bool blueAccent() const;

  // Persists the normal (non-maximized) window rectangle supplied by QML.
  Q_INVOKABLE QRect workAreaAt(int x, int y) const;
  Q_INVOKABLE void saveWindowGeometry(int x, int y, int width, int height);
  // Accepts only 0 (unlimited), 5, 10, 20; anything else falls back to 10.
  Q_INVOKABLE void setBackupRetention(int retention);
  Q_INVOKABLE void setBlueAccent(bool enabled);

  Q_INVOKABLE QVariantMap gameDetails(const QString& id) const;

  // Full stored entry for C++ consumers such as BackupController. Returns an
  // empty Game (empty id and name) when the id is unknown. Not exposed to QML
  // so save paths stay on the same read-only surface as gameDetails.
  Game gameCopy(const QString& id) const;

  // Persists edits from the properties dialog. Only the user-editable fields
  // are taken from the map; playtime/last-played/addedAt and the id are
  // preserved from the stored entry.
  Q_INVOKABLE bool saveGame(const QVariantMap& data);

  // Removes only the library entry; files on disk are never deleted.
  Q_INVOKABLE void removeGame(const QString& id);

  Q_INVOKABLE void setFavorite(const QString& id, bool favorite);
  Q_INVOKABLE void setViewMode(const QString& mode);
  Q_INVOKABLE void setSearchText(const QString& text);
  Q_INVOKABLE void setSortMode(const QString& mode);

  // Re-reads the library file, for example after an external edit or F5.
  Q_INVOKABLE void reloadLibrary();

  Q_INVOKABLE QString logPath() const;
  // Opens Explorer with the log file selected (or its folder when the file
  // does not exist yet). Used by the actionable error toast.
  Q_INVOKABLE void openLogFolder() const;
  Q_INVOKABLE QString appVersion() const;
  // Re-reads SPI_GETCLIENTAREAANIMATION and emits reducedMotionChanged when it
  // differs from the cached value.
  Q_INVOKABLE void refreshReducedMotion();

  // Scans a folder (or the parent of a dropped executable) for launchable
  // candidates and reports them through scanCompleted. The scan runs on a
  // worker thread; cancelScan() invalidates its eventual result.
  Q_INVOKABLE void scanFolder(const QUrl& folder);
  Q_INVOKABLE void cancelScan();

  // Adds a game and derives a hero image. When coverPath is a relative path
  // previously returned by importCover it is used; otherwise the exe icon is
  // imported as the cover. Emits errorOccurred on failure and gameAdded on
  // success.
  Q_INVOKABLE void addGame(const QString& name, const QUrl& exe,
                           const QString& arguments,
                           const QUrl& workingDirectory,
                           const QString& coverPath = {});

  // Imports a user-chosen cover image and returns its path relative to the
  // data directory (empty on failure, with errorOccurred emitted).
  Q_INVOKABLE QString importCover(const QUrl& imageUrl);

  // Converts a native path typed in QML into a file URL.
  Q_INVOKABLE QUrl toFileUrl(const QString& path) const;
  Q_INVOKABLE QString localPath(const QUrl& url) const;
  Q_INVOKABLE bool sameSaveFolder(const QString& left, const QString& right) const;

  // Resolves a data-directory-relative path (for example a cover path) to a
  // local file URL for previews.
  Q_INVOKABLE QUrl fileUrl(const QString& relativePath) const;

  // Launches a game, tracks its whole process tree on a background thread and
  // records the play session once every process has exited.
  Q_INVOKABLE void launchGame(const QString& id);

  void lockSaves(const QString& id) { saveLocks_.insert(id); }
  void unlockSaves(const QString& id) { saveLocks_.remove(id); }
  bool autoBackup() const { return settingsValues_.autoBackup; }
  Q_INVOKABLE void setAutoBackup(bool enabled);

  // Replaces the stored save locations. The first path becomes primary and
  // labels default to 主存档 / 存档 N. Only library metadata is written; save
  // folders on disk are never created, modified, or deleted.
  Q_INVOKABLE bool setSavePaths(const QString& id, const QVariantList& paths);

  // Opens Explorer with the game's executable selected. Read-only: the file
  // and its folder are never modified. Emits errorOccurred when the stored
  // executable is missing.
  Q_INVOKABLE void openGameFolder(const QString& id);

  // Opens the given save folder, or the primary one when path is empty. Emits
  // savePathMissing when no path is configured or the folder no longer exists
  // so the UI can offer the save-location wizard.
  Q_INVOKABLE void openSaveFolder(const QString& id, const QString& path = {});

 signals:
  void scanCompleted(const QVariantList& candidates);
  void scanStarted();
  void scanCancelled();
  void scanInProgressChanged();
  void gameAdded(const QString& id);
  void errorOccurred(const QString& message);
  void gameRunningChanged(const QString& id, bool running);
  void sessionRecorded(const QString& id, qint64 seconds);
  void heroChanged();
  void viewModeChanged();
  void sortModeChanged();
  void searchTextChanged();
  // Emitted after any add/remove/edit/load that can change the totals.
  void countsChanged();
  void runningGameCountChanged();
  void reducedMotionChanged();
  void backupRetentionChanged();
  void autoBackupChanged();
  void sessionEnded(const QString& id);
  void blueAccentChanged();
  // Emitted after any edit that changes persisted game data. The properties
  // dialog uses it to confirm a successful save.
  void libraryChanged();
  void gameRemoved(const QString& id);
  // Emitted when openSaveFolder cannot open a folder: path is empty when no
  // save location is configured yet, otherwise it is the stale path.
  void savePathMissing(const QString& id, const QString& path);

 private:
  void persistSettings();

  QString dataDir_;
  std::unique_ptr<GameLibrary> library_;
  std::unique_ptr<SettingsStore> settings_;
  AppSettings settingsValues_;
  std::unique_ptr<CoverService> cover_;
  std::unique_ptr<GameListModel> model_;
  HeroState hero_;
  // Ids with a live launch watcher. Guards against a double click starting a
  // second process for the same game before the first exits.
  std::map<QString, std::jthread> activeLaunches_;
  QSet<QString> saveLocks_;
  bool reducedMotion_ = false;
  // Bumped by cancelScan/new scans; a worker only applies its result when the
  // generation still matches.
  quint64 scanGeneration_ = 0;
  bool scanInProgress_ = false;
};

}  // namespace cy
