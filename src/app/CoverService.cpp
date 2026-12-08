#include "app/CoverService.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QSaveFile>
#include <QString>

#include <utility>

#include "core/PathUtils.h"

namespace cy {
namespace {

QString dataDirString(const std::filesystem::path& dataDir) {
  return QString::fromStdString(path::toUtf8(dataDir));
}

QString u8(const std::string& text) {
  return QString::fromUtf8(text.c_str(), static_cast<qsizetype>(text.size()));
}

// Returns the absolute covers/ directory, creating it when missing.
QString ensureCoversDir(const std::filesystem::path& dataDir, QString* error) {
  const QDir root(dataDirString(dataDir));
  const QString coversPath = root.filePath(QStringLiteral("covers"));
  if (!QDir(coversPath).exists() && !root.mkpath(QStringLiteral("covers"))) {
    *error = QStringLiteral("无法创建封面目录：%1").arg(coversPath);
    return {};
  }
  return coversPath;
}

// Encodes the image as PNG, names it by the content hash and writes it under
// covers/. Returns the relative path on success.
Result<std::string> savePng(const std::filesystem::path& dataDir,
                            const QImage& image) {
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
    return Result<std::string>::failure("failed to encode cover as PNG");
  }

  QString error;
  const QString coversPath = ensureCoversDir(dataDir, &error);
  if (coversPath.isEmpty()) {
    return Result<std::string>::failure(error.toUtf8().toStdString());
  }

  const QString hash = QString::fromLatin1(
      QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
  const QString relative = QStringLiteral("covers/%1.png").arg(hash);
  const QString absolute =
      QDir(coversPath).filePath(hash + QStringLiteral(".png"));

  QSaveFile file(absolute);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    return Result<std::string>::failure("failed to write cover file");
  }
  return Result<std::string>::success(relative.toUtf8().toStdString());
}

// Extracts the first large icon embedded in the executable. Failure messages
// carry the original UTF-8 path for logging.
Result<QImage> extractIcon(const std::filesystem::path& exePath,
                           const std::string& exeUtf8) {
  const std::wstring widePath = exePath.wstring();
  // Ask for the embedded icon count first so executables without an icon
  // resource keep the QML fallback instead of a generic shell icon.
  const UINT iconCount =
      ExtractIconExW(widePath.c_str(), -1, nullptr, nullptr, 0);
  if (iconCount == 0) {
    return Result<QImage>::failure("executable has no embedded icon: " +
                                   exeUtf8);
  }

  HICON icon = nullptr;
  if (ExtractIconExW(widePath.c_str(), 0, &icon, nullptr, 1) == 0 ||
      icon == nullptr) {
    return Result<QImage>::failure("failed to extract icon: " + exeUtf8);
  }

  const QImage image = QImage::fromHICON(icon).copy();
  DestroyIcon(icon);
  if (image.isNull()) {
    return Result<QImage>::failure("failed to convert icon to image: " +
                                   exeUtf8);
  }
  return Result<QImage>::success(image);
}

}  // namespace

CoverService::CoverService(std::filesystem::path dataDir)
    : dataDir_(std::move(dataDir)) {}

Result<std::string> CoverService::importCoverFromExe(
    const std::string& exeUtf8) {
  const std::filesystem::path exePath = path::fromUtf8(exeUtf8);
  std::error_code ec;
  if (exePath.empty() || !std::filesystem::is_regular_file(exePath, ec) || ec) {
    return Result<std::string>::failure("executable not found: " + exeUtf8);
  }

  const Result<QImage> icon = extractIcon(exePath, exeUtf8);
  if (!icon.ok) return Result<std::string>::failure(icon.error);
  return savePng(dataDir_, icon.value);
}

Result<std::string> CoverService::exeIconDataUrl(const std::string& exeUtf8) {
  const std::filesystem::path exePath = path::fromUtf8(exeUtf8);
  std::error_code ec;
  if (exePath.empty() || !std::filesystem::is_regular_file(exePath, ec) || ec) {
    return Result<std::string>::failure("executable not found: " + exeUtf8);
  }

  const Result<QImage> icon = extractIcon(exePath, exeUtf8);
  if (!icon.ok) return Result<std::string>::failure(icon.error);

  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly) || !icon.value.save(&buffer, "PNG")) {
    return Result<std::string>::failure("failed to encode icon as PNG");
  }

  const QString dataUrl = QStringLiteral("data:image/png;base64,") +
                          QString::fromLatin1(bytes.toBase64());
  return Result<std::string>::success(dataUrl.toUtf8().toStdString());
}

Result<std::string> CoverService::importCoverFromFile(
    const std::string& imageUtf8) {
  const QString path = u8(imageUtf8);
  if (path.isEmpty() || !QFileInfo::exists(path)) {
    return Result<std::string>::failure("image not found: " + imageUtf8);
  }

  QImage image(path);
  if (image.isNull()) {
    return Result<std::string>::failure("failed to load image: " + imageUtf8);
  }

  // Keep the aspect ratio but never store more than 600x900.
  constexpr int kMaxWidth = 600;
  constexpr int kMaxHeight = 900;
  if (image.width() > kMaxWidth || image.height() > kMaxHeight) {
    image = image.scaled(kMaxWidth, kMaxHeight, Qt::KeepAspectRatio,
                         Qt::SmoothTransformation);
  }
  if (image.isNull()) {
    return Result<std::string>::failure("failed to scale image: " + imageUtf8);
  }
  return savePng(dataDir_, image);
}

Result<std::string> CoverService::generateHero(
    const std::string& coverRelativePath) {
  QString error;
  const QString coversPath = ensureCoversDir(dataDir_, &error);
  if (coversPath.isEmpty()) {
    return Result<std::string>::failure(error.toUtf8().toStdString());
  }

  const QString coverPath =
      QDir(dataDirString(dataDir_)).filePath(u8(coverRelativePath));
  QImage cover(coverPath);
  if (cover.isNull()) {
    return Result<std::string>::failure("failed to load cover: " +
                                        coverRelativePath);
  }

  // Center-crop to 16:9 before scaling so the hero never stretches.
  constexpr double kTargetAspect = 16.0 / 9.0;
  const int width = cover.width();
  const int height = cover.height();
  QRect crop;
  if (static_cast<double>(width) / height > kTargetAspect) {
    const int cropWidth = qMax(1, qRound(height * kTargetAspect));
    crop = QRect((width - cropWidth) / 2, 0, cropWidth, height);
  } else {
    const int cropHeight = qMax(1, qRound(width / kTargetAspect));
    crop = QRect(0, (height - cropHeight) / 2, width, cropHeight);
  }

  constexpr int kHeroWidth = 1280;
  constexpr int kHeroHeight = 720;
  const QImage cropped = cover.copy(crop);
  if (cropped.isNull()) {
    return Result<std::string>::failure("failed to crop cover: " +
                                        coverRelativePath);
  }

  // Offline blur: shrink to 1/8 size, then upsample back with smoothing.
  const QImage blurred =
      cropped.scaled(kHeroWidth, kHeroHeight, Qt::IgnoreAspectRatio,
                     Qt::SmoothTransformation)
          .scaled(kHeroWidth / 8, kHeroHeight / 8, Qt::IgnoreAspectRatio,
                  Qt::SmoothTransformation)
          .scaled(kHeroWidth, kHeroHeight, Qt::IgnoreAspectRatio,
                  Qt::SmoothTransformation);

  const QString base = QFileInfo(coverPath).completeBaseName();
  const QString stem = base.isEmpty() ? QStringLiteral("hero") : base;
  const QString webpRelative =
      QStringLiteral("covers/%1_hero.webp").arg(stem);
  if (blurred.save(
          QDir(coversPath).filePath(stem + QStringLiteral("_hero.webp")),
          "WEBP", 90)) {
    return Result<std::string>::success(webpRelative.toUtf8().toStdString());
  }

  const QString pngRelative = QStringLiteral("covers/%1_hero.png").arg(stem);
  if (blurred.save(
          QDir(coversPath).filePath(stem + QStringLiteral("_hero.png")),
          "PNG")) {
    return Result<std::string>::success(pngRelative.toUtf8().toStdString());
  }
  return Result<std::string>::failure("failed to write hero image");
}

}  // namespace cy
