#pragma once
#include <QDateTime>
#include <QSqlDatabase>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include "../models/DiaryEntry.h"
#include "../models/CapsuleReply.h"
#include "../models/MoodHistory.h"
#include <optional>

class Database {
public:
  static Database& instance();

  static QString defaultDataDir();

  bool open(const QString& dirPath);
  void close();
  bool migrate();
  QString lastError() const { return m_lastError; }

  QString today();
  bool refreshMoodHistory(const QDate& today, MoodHistory& history);
  std::optional<MoodMonth> moodReport(const QDate& month);

  QVector<DiaryEntry> listEntries();
  QVector<DiaryEntry> search(const QString& query);
  DiaryEntry getEntry(const QString& id);
  DiaryEntry firstEntryOn(const QString& date);
  QString createEntry(DiaryEntry& entry);
  bool updateEntry(const DiaryEntry& entry);
  bool updateScrapbook(const QString& id, const QString& json);
  bool saveScrapbookForDate(const QString& date, const QString& json);
  bool deleteEntry(const QString& id, int revision);
  bool getCapsuleReply(const QString& capsuleId, CapsuleReply& reply);
  bool saveCapsuleReply(const QString& capsuleId, CapsuleReply& reply);
  bool openCapsule(const QString& id, const QDateTime& verifiedUtc, const QString& expectedEnvelope = {});

private:
  Database() = default;
  Q_DISABLE_COPY(Database)

  QSqlDatabase m_db;
  QString m_lastError;
  QString m_today;

  DiaryEntry rowToEntry(class QSqlQuery& q) const;
  void refreshToday();
};
