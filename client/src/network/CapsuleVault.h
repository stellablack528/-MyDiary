#pragma once

#include "../models/DiaryEntry.h"
#include <QDateTime>
#include <QUrl>
#include <functional>
#include <optional>

namespace capsule {
struct PendingSeal {
  DiaryEntry entry;
  QString key;
  QByteArray fingerprint;
  qint64 unlockAt = 0;
};

struct OpenedLetter {
  QString title;
  QString body;
  QDateTime verifiedUtc;
};

QByteArray fingerprint(const DiaryEntry& entry, const QUrl& origin);
std::optional<PendingSeal> prepare(const DiaryEntry& entry, const QUrl& origin);
void deposit(const PendingSeal& pending, QObject* context, std::function<void(QString)> done);
void release(const DiaryEntry& entry, QObject* context,
             std::function<void(std::optional<OpenedLetter>, QString)> done);
}
