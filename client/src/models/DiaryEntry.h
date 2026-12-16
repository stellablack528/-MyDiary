#pragma once
#include <QDate>
#include <QString>
#include <QtGlobal>

struct DiaryEntry {
  QString id;
  QString date;        // YYYY-MM-DD
  QString title;
  QString body;
  QString mood;        // Legacy mood key used by the original diary client.
  QString moodEmoji;
  QString paper = QStringLiteral("plain");
  QString unlockOn;    // YYYY-MM-DD or empty
  QString openedAt;
  QString capsuleEnvelope;
  bool hasCapsuleEnvelope = false;
  QString createdAt;
  QString updatedAt;
  int revision = 1;
  QString visibility = "PRIVATE";
  QString notebookId;
  QString scrapbookJson;

  // 派生字段
  QString status;      // "" | "sealed" | "ready" | "opened"
  int daysLeft = 0;
  QString preview;

  bool isEncryptedCapsule() const { return hasCapsuleEnvelope || !capsuleEnvelope.isEmpty(); }
  bool isCapsule() const { return !status.isEmpty(); }

  static QString displayMood(const QString& emoji, const QString& legacyKey) {
    if (!emoji.isEmpty()) return emoji;
    if (legacyKey == QStringLiteral("calm")) return QStringLiteral("🌿");
    if (legacyKey == QStringLiteral("sad")) return QStringLiteral("😔");
    if (legacyKey == QStringLiteral("heavy")) return QStringLiteral("😞");
    if (legacyKey == QStringLiteral("hopeful")) return QStringLiteral("✨");
    if (legacyKey == QStringLiteral("healing")) return QStringLiteral("🫶");
    return {};
  }

  // 根据 today 计算状态/倒计时/预览
  static void derive(DiaryEntry& e, const QString& today) {
    e.status.clear();
    e.daysLeft = 0;
    if (!e.unlockOn.isEmpty()) {
      if (!e.openedAt.isEmpty()) e.status = "opened";
      else if (e.unlockOn <= today) e.status = "ready";
      else {
        e.status = "sealed";
        const qint64 d = QDate::fromString(e.unlockOn, Qt::ISODate).toJulianDay()
                         - QDate::fromString(today, Qt::ISODate).toJulianDay();
        e.daysLeft = int(qMax<qint64>(0, d));
      }
    }
    if ((e.unlockOn.isEmpty() || !e.openedAt.isEmpty()) && e.preview.isEmpty() && !e.body.isEmpty())
      e.preview = e.body.left(180);
  }
};
