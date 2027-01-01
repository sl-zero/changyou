#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QSize>
#include <QString>

#include <vector>

#include "core/Types.h"

namespace cy {

// Exposes the core game library to QML. Cover and hero paths are stored as
// paths relative to the data directory and converted to local file URLs here.
//
// The full library stays in insertion order in games_; visible_ holds indices
// into it after applying the search text, the view mode and the sort mode.
// Every row-based API (rowCount/data/gameIdAt/indexOfGame) works on the
// visible rows so QML's GridView follows filtering and sorting automatically.
class GameListModel : public QAbstractListModel {
  Q_OBJECT
 public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    NameRole,
    ExecutableRole,
    CoverUrlRole,
    CoverSmallRole,
    HeroUrlRole,
    FavoriteRole,
    PlaytimeRole,
    LastPlayedRole,
    RunningRole,
    MissingRole,
    SaveCountRole
  };

  explicit GameListModel(QString dataDir, QObject* parent = nullptr);

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  void setGames(const std::vector<Game>& games);
  // Shared by the grid and the hero. An explicit reload invalidates all sizes.
  QSize imageSize(const std::string& relativePath) const;
  void setRunning(const QString& id, bool running);
  // Updates the stored game and its visible row. The row is inserted,
  // removed or refreshed when the edit changes whether/where it matches the
  // current filter and sort, so editing a name or unfavoriting a game in the
  // favorites view is reflected immediately.
  void refreshGame(const Game& game);

  // String-based filter API keeps QML free of C++ enums.
  void setSearchText(const QString& text);
  void setSortMode(const QString& mode);  // "name"|"recent"|"playtime"|"added"
  void setViewMode(const QString& mode);  // "all"|"recent"|"favorites"
  QString searchText() const { return searchText_; }
  QString sortMode() const { return sortMode_; }
  QString viewMode() const { return viewMode_; }

  // QML helpers: stable id lookup for keyboard navigation and for the hero
  // panel's launch button state.
  Q_INVOKABLE QString gameIdAt(int row) const;
  Q_INVOKABLE int indexOfGame(const QString& id) const;
  Q_INVOKABLE bool isRunning(const QString& id) const;
  int runningCount() const { return static_cast<int>(running_.size()); }

 private:
  struct Row {
    explicit Row(const Game& source);
    Game game;
    QString name;
    QString sortName;
  };
  bool matchesFilter(const Row& row) const;
  bool lessThan(int leftSource, int rightSource) const;
  int visibleRowFor(int sourceIndex) const;
  int sortedInsertPosition(int sourceIndex) const;
  void rebuildVisible();

  QString dataDir_;
  // Source of truth: every known game in insertion order.
  std::vector<Row> games_;
  // Indices into games_ that pass the filter, in sort order.
  std::vector<int> visible_;
  QString searchText_;
  QString query_;
  QString sortMode_ = QStringLiteral("added");
  QString viewMode_ = QStringLiteral("all");
  QSet<QString> running_;
  mutable QHash<QString, QSize> imageSizes_;
};

}  // namespace cy
