#pragma once

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QImage>

#include "InteractionSmoke.h"

namespace interaction {
inline int model(const Session& session) {
  auto& app = session.app;
  auto* library = app.gameModel();
  const auto id = library->gameIdAt(0);
  const auto other = library->gameIdAt(1);
  const auto original = app.gameDetails(id);
  const QString cover = original.value("coverPath").toString();
  const QString hero = original.value("heroPath").toString();
  if (cover.isEmpty() || hero.isEmpty() || original.value("coverWidth").toInt() <= 0 ||
      original.value("heroWidth").toInt() <= 0) return fail("image fixtures");

  QElapsedTimer timer;
  timer.start();
  for (int i = 0; i < 2000; ++i) {
    if (app.gameDetails(id).value("coverWidth") != original.value("coverWidth"))
      return fail("repeat detail lookup");
  }
  std::fprintf(stderr, "2000 detail reads: %lld us\n", timer.nsecsElapsed() / 1000);

  cy::GameListModel rows(app.dataDir());
  std::vector<cy::Game> games;
  for (int i = 0; i < 2000; ++i) {
    cy::Game game;
    game.id = std::to_string(i + 10000);
    game.name = "星光 / summer " + std::to_string((i * 13) % 491);
    games.push_back(game);
  }
  rows.setGames(games);
  timer.restart();
  for (int i = 0; i < 5; ++i) {
    rows.setSortMode("name");
    rows.setSortMode("playtime");
  }
  std::fprintf(stderr, "10 sorts of 2000 games: %lld us\n", timer.nsecsElapsed() / 1000);
  rows.setSearchText("  SUMMER 0  ");
  if (rows.rowCount() != 5 || rows.gameIdAt(0) != "10000" || rows.gameIdAt(4) != "11964")
    return fail("search and stable tie ordering");
  QAbstractItemModelTester tester(&rows, QAbstractItemModelTester::FailureReportingMode::Fatal);
  games[0].name = "spring";
  rows.refreshGame(games[0]);
  if (rows.rowCount() != 4) return fail("rename removes search hit");
  rows.setSearchText("");
  rows.setSortMode("name");
  games[1].name = "AA";
  games[2].name = "BB";
  rows.refreshGame(games[2]);
  rows.refreshGame(games[1]);
  rows.setSearchText("a");
  if (rows.rowCount() != 1 || rows.gameIdAt(0) != "10001") return fail("updated search key");
  auto extra = games[1];
  extra.id = "new";
  extra.name = "aaa";
  rows.refreshGame(extra);
  if (rows.rowCount() != 2 || rows.gameIdAt(0) != "10001" || rows.gameIdAt(1) != "new")
    return fail("sorted append");

  // Overwrite only the disposable fixture. Until F5, all views should use
  // the same metadata, even if a favorite or a play-time counter changes.
  const QDir root(app.dataDir());
  QImage replacement(47, 71, QImage::Format_RGB32);
  replacement.fill(Qt::blue);
  for (const auto& file : {cover, hero}) {
    const auto path = root.filePath(file);
    if (!QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner) ||
        !replacement.save(path)) return fail("synthetic image replacement");
  }
  app.setFavorite(other, true);
  app.setFavorite(id, true);
  const auto warmed = app.gameDetails(id);
  if (warmed.value("coverWidth") != original.value("coverWidth") ||
      warmed.value("heroWidth") != original.value("heroWidth"))
    return fail("unrelated edits discard image metadata");
  app.reloadLibrary();
  const auto refreshed = app.gameDetails(id);
  if (refreshed.value("coverWidth").toInt() != 47 || refreshed.value("heroHeight").toInt() != 71 ||
      !library->data(library->index(library->indexOfGame(id)), cy::GameListModel::CoverSmallRole).toBool())
    return fail("explicit refresh rereads dimensions");
  for (const auto& path : {QStringLiteral("D:/存档 #100%/01"),
                           QStringLiteral("//server/share/ゲーム/Saves")}) {
    if (app.localPath(app.toFileUrl(path)) != path) return fail("URL path round trip");
  }
  const auto path = QDir(app.dataDir()).filePath("save");
  if (!QDir().mkpath(path) || !app.setSavePaths(id, {path})) return fail("set one save");
  const auto alias = QDir::toNativeSeparators(path.toUpper() + "/child/../");
  if (app.setSavePaths(id, {path, alias}) || app.gameCopy(id).savePaths.size() != 1)
    return fail("duplicate folders via wizard");
  auto form = app.gameDetails(id);
  QVariantList duplicate{QVariantMap{{"path", path}}, QVariantMap{{"path", alias}}};
  form["savePaths"] = duplicate;
  if (app.saveGame(form) || app.gameCopy(id).savePaths.size() != 1)
    return fail("duplicate folders via properties");
  form["savePaths"] = QVariantList{QVariantMap{{"path", path}, {"label", "A"}},
                                    QVariantMap{{"path", path + "2"}, {"primary", true}}};
  if (!app.saveGame(form)) return fail("save distinct folders");
  const auto updated = app.gameCopy(id).savePaths;
  if (updated.size() != 2 || updated[0].primary || !updated[1].primary ||
      updated[0].label != "A") return fail("preserve primary and labels");
  return 0;
}
}  // namespace interaction
