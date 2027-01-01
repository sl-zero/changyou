#include "app/GameListModel.h"

#include <QDir>
#include <QImageReader>
#include <QSize>
#include <QUrl>
#include <QVariant>

#include <algorithm>
#include <utility>

namespace cy {
namespace {

QString u8(const std::string& text) { return QString::fromStdString(text); }

QVariant fileUrl(const QString& dataDir, const std::string& relativePath) {
  if (relativePath.empty()) return QString();
  const QDir root(dataDir);
  return QUrl::fromLocalFile(root.filePath(u8(relativePath)));
}

// Fold once per row. Preserve the system's locale-aware title ordering.
int compareNames(const QString& a, const QString& b) {
  const int result = QString::localeAwareCompare(a, b);
  if (result != 0) return result;
  return QString::compare(a, b, Qt::CaseSensitive);
}

// Descending ISO-8601 comparison with never-played games after played ones.
int compareIsoDescending(const std::string& left, const std::string& right) {
  if (left == right) return 0;
  if (left.empty()) return 1;
  if (right.empty()) return -1;
  return left < right ? 1 : -1;
}

QString normalizedSortMode(const QString& mode) {
  if (mode == QStringLiteral("name") || mode == QStringLiteral("recent") ||
      mode == QStringLiteral("playtime") || mode == QStringLiteral("added")) {
    return mode;
  }
  return QStringLiteral("added");
}

QString normalizedViewMode(const QString& mode) {
  if (mode == QStringLiteral("recent") ||
      mode == QStringLiteral("favorites")) {
    return mode;
  }
  return QStringLiteral("all");
}

}  // namespace

GameListModel::Row::Row(const Game& source)
    : game(source), name(u8(source.name)), sortName(name.toCaseFolded()) {}

GameListModel::GameListModel(QString dataDir, QObject* parent)
    : QAbstractListModel(parent), dataDir_(std::move(dataDir)) {}

int GameListModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(visible_.size());
}

QVariant GameListModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() < 0 ||
      index.row() >= static_cast<int>(visible_.size())) {
    return {};
  }

  const auto& row = games_[visible_[index.row()]];
  const Game& game = row.game;
  switch (role) {
    case IdRole:
      return u8(game.id);
    case NameRole:
      return row.name;
    case ExecutableRole:
      return u8(game.executable);
    case CoverUrlRole: {
      const QSize size = imageSize(game.coverPath);
      return size.isValid() ? fileUrl(dataDir_, game.coverPath) : QString();
    }
    case CoverSmallRole: {
      const QSize size = imageSize(game.coverPath);
      return size.isValid() &&
             (size.width() < 256 || size.height() < 256);
    }
    case HeroUrlRole:
      return fileUrl(dataDir_, game.heroPath);
    case FavoriteRole:
      return game.favorite;
    case PlaytimeRole:
      return QVariant::fromValue<qlonglong>(game.playtimeSeconds);
    case LastPlayedRole:
      return u8(game.lastPlayedAt);
    case RunningRole:
      return running_.contains(u8(game.id));
    case MissingRole:
      return game.missing;
    case SaveCountRole:
      return static_cast<int>(game.savePaths.size());
    default:
      return {};
  }
}

QHash<int, QByteArray> GameListModel::roleNames() const {
  return {{IdRole, "gameId"},       {NameRole, "name"},
          {ExecutableRole, "executable"}, {CoverUrlRole, "coverUrl"},
          {CoverSmallRole, "coverSmall"}, {HeroUrlRole, "heroUrl"},
          {FavoriteRole, "favorite"},
          {PlaytimeRole, "playtime"}, {LastPlayedRole, "lastPlayed"},
          {RunningRole, "running"}, {MissingRole, "missing"},
          {SaveCountRole, "saveCount"}};
}

QSize GameListModel::imageSize(const std::string& relativePath) const {
  if (relativePath.empty()) return {};
  const QString relative = u8(relativePath);
  const auto cached = imageSizes_.constFind(relative);
  if (cached != imageSizes_.constEnd()) return cached.value();

  const QSize size =
      QImageReader(QDir(dataDir_).filePath(relative)).size();
  imageSizes_.insert(relative, size);
  return size;
}

void GameListModel::setGames(const std::vector<Game>& games) {
  beginResetModel();
  games_.clear();
  games_.reserve(games.size());
  imageSizes_.clear();

  // Keep the running state only for games that are still present.
  QSet<QString> retained;
  for (const Game& game : games) {
    games_.emplace_back(game);
    const QString id = u8(game.id);
    if (running_.contains(id)) retained.insert(id);
  }
  running_ = std::move(retained);
  rebuildVisible();
  endResetModel();
}

void GameListModel::setRunning(const QString& id, bool running) {
  if (running_.contains(id) == running) return;

  if (running) {
    running_.insert(id);
  } else {
    running_.remove(id);
  }

  for (std::size_t source = 0; source < games_.size(); ++source) {
    if (u8(games_[source].game.id) != id) continue;
    const int row = visibleRowFor(static_cast<int>(source));
    if (row >= 0) {
      const QModelIndex changed = index(row, 0);
      emit dataChanged(changed, changed, {RunningRole});
    }
    return;
  }
}

void GameListModel::refreshGame(const Game& game) {
  int source = -1;
  for (std::size_t i = 0; i < games_.size(); ++i) {
    if (games_[i].game.id == game.id) {
      source = static_cast<int>(i);
      break;
    }
  }

  // A newly added game is not in the model yet; insert it at its sorted
  // position so the grid updates without resetting the whole model.
  if (source < 0) {
    const int newSource = static_cast<int>(games_.size());
    games_.emplace_back(game);
    if (!matchesFilter(games_.back())) return;

    const int position = sortedInsertPosition(newSource);
    beginInsertRows(QModelIndex(), position, position);
    visible_.insert(visible_.begin() + position, newSource);
    endInsertRows();
    return;
  }

  auto& previous = games_[source];
  // Cover imports are content-addressed. A title, favorite or session edit
  // leaves both image files alone. F5 handles in-place changes by other apps.
  const auto invalidateChanged = [this](const std::string& oldPath, const std::string& newPath) {
    if (oldPath != newPath) {
      imageSizes_.remove(u8(oldPath));
      imageSizes_.remove(u8(newPath));
    }
  };
  invalidateChanged(previous.game.coverPath, game.coverPath);
  invalidateChanged(previous.game.heroPath, game.heroPath);
  previous = Row(game);
  const int row = visibleRowFor(source);
  const bool show = matchesFilter(previous);

  if (row >= 0 && show) {
    // An edit can change the sort key (for example renaming while sorted by
    // name). Keep the visible order valid without resetting the whole model.
    const int count = static_cast<int>(visible_.size());
    const bool orderedBefore = row == 0 || !lessThan(source, visible_[row - 1]);
    const bool orderedAfter =
        row + 1 >= count || !lessThan(visible_[row + 1], source);
    if (orderedBefore && orderedAfter) {
      const QModelIndex changed = index(row, 0);
      emit dataChanged(changed, changed);
      return;
    }

    std::vector<int> others;
    others.reserve(visible_.size() - 1);
    for (int i = 0; i < count; ++i) {
      if (i != row) others.push_back(visible_[i]);
    }
    int position = 0;
    while (position < static_cast<int>(others.size()) &&
           !lessThan(source, others[static_cast<std::size_t>(position)])) {
      ++position;
    }
    // beginMoveRows wants a destination in pre-move coordinates.
    const int destination = position <= row ? position : position + 1;
    beginMoveRows(QModelIndex(), row, row, QModelIndex(), destination);
    visible_.erase(visible_.begin() + row);
    visible_.insert(visible_.begin() + position, source);
    endMoveRows();

    const QModelIndex changed = index(position, 0);
    emit dataChanged(changed, changed);
    return;
  }

  // The edit moved the game out of (or into) the current view, for example
  // unfavoriting it while the favorites view is active.
  if (row >= 0 && !show) {
    beginRemoveRows(QModelIndex(), row, row);
    visible_.erase(visible_.begin() + row);
    endRemoveRows();
    return;
  }

  if (row < 0 && show) {
    const int position = sortedInsertPosition(source);
    beginInsertRows(QModelIndex(), position, position);
    visible_.insert(visible_.begin() + position, source);
    endInsertRows();
  }
}

void GameListModel::setSearchText(const QString& text) {
  if (searchText_ == text) return;
  searchText_ = text;
  query_ = text.trimmed();
  beginResetModel();
  rebuildVisible();
  endResetModel();
}

void GameListModel::setSortMode(const QString& mode) {
  const QString normalized = normalizedSortMode(mode);
  if (sortMode_ == normalized) return;
  sortMode_ = normalized;
  beginResetModel();
  rebuildVisible();
  endResetModel();
}

void GameListModel::setViewMode(const QString& mode) {
  const QString normalized = normalizedViewMode(mode);
  bool changed = false;
  if (viewMode_ != normalized) {
    viewMode_ = normalized;
    changed = true;
  }
  // The recent view is defined as "most recently played first"; entering it
  // therefore selects the recent sort. The user may still pick another sort
  // while staying in the view.
  if (viewMode_ == QStringLiteral("recent") &&
      sortMode_ != QStringLiteral("recent")) {
    sortMode_ = QStringLiteral("recent");
    changed = true;
  }
  if (!changed) return;

  beginResetModel();
  rebuildVisible();
  endResetModel();
}

bool GameListModel::matchesFilter(const Row& row) const {
  const Game& game = row.game;
  if (viewMode_ == QStringLiteral("recent") && game.lastPlayedAt.empty()) {
    return false;
  }
  if (viewMode_ == QStringLiteral("favorites") && !game.favorite) {
    return false;
  }

  return query_.isEmpty() || row.name.contains(query_, Qt::CaseInsensitive);
}

bool GameListModel::lessThan(int leftSource, int rightSource) const {
  const auto& left = games_[leftSource];
  const auto& right = games_[rightSource];
  const auto& a = left.game;
  const auto& b = right.game;

  int result = 0;
  if (sortMode_ == QStringLiteral("recent")) {
    result = compareIsoDescending(a.lastPlayedAt, b.lastPlayedAt);
  } else if (sortMode_ == QStringLiteral("playtime")) {
    if (a.playtimeSeconds != b.playtimeSeconds) {
      return a.playtimeSeconds > b.playtimeSeconds;
    }
  } else if (sortMode_ == QStringLiteral("added")) {
    result = compareIsoDescending(a.addedAt, b.addedAt);
  }

  if (result != 0) return result < 0;

  // Stable tie-breakers keep the order deterministic.
  result = compareNames(left.sortName, right.sortName);
  if (result != 0) return result < 0;
  return a.id < b.id;
}

int GameListModel::visibleRowFor(int sourceIndex) const {
  for (std::size_t row = 0; row < visible_.size(); ++row) {
    if (visible_[row] == sourceIndex) return static_cast<int>(row);
  }
  return -1;
}

int GameListModel::sortedInsertPosition(int sourceIndex) const {
  int low = 0;
  int high = static_cast<int>(visible_.size());
  while (low < high) {
    const int middle = (low + high) / 2;
    if (lessThan(sourceIndex, visible_[static_cast<std::size_t>(middle)])) {
      high = middle;
    } else {
      low = middle + 1;
    }
  }
  return low;
}

void GameListModel::rebuildVisible() {
  visible_.clear();
  visible_.reserve(games_.size());
  for (std::size_t i = 0; i < games_.size(); ++i) {
    if (matchesFilter(games_[i])) visible_.push_back(static_cast<int>(i));
  }
  std::sort(visible_.begin(), visible_.end(),
            [this](int left, int right) { return lessThan(left, right); });
}

QString GameListModel::gameIdAt(int row) const {
  if (row < 0 || row >= static_cast<int>(visible_.size())) return {};
  return u8(games_[visible_[row]].game.id);
}

int GameListModel::indexOfGame(const QString& id) const {
  const auto key = id.toStdString();
  for (int row = 0; row < static_cast<int>(visible_.size()); ++row) {
    if (games_[visible_[row]].game.id == key) return row;
  }
  return -1;
}

bool GameListModel::isRunning(const QString& id) const {
  return running_.contains(id);
}

}  // namespace cy
