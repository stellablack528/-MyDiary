#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QMap>
#include <QStringList>

struct MoodDay {
  int entries = 0;
  QString emoji;
};

struct MoodMonth {
  int recordedDays = 0;
  int topMoodDays = 0;
  QStringList topMoods;
  QDateTime latestWriting;

  QJsonObject toJson() const;
  static MoodMonth fromJson(const QJsonObject& json);
};

class MoodHistory {
public:
  // Add entries in reverse creation order, with a stable order for equal timestamps.
  void add(const QDate& day, const QString& emoji, const QString& legacy, const QDateTime& createdAt);
  MoodDay day(const QDate& date) const { return m_days.value(date); }
  QList<QDate> months() const;
  void setReportStart(const QDate& first) { m_reportStart = first; }
  int firstYear(int fallback) const;
  MoodMonth summarize(const QDate& month) const;

private:
  QMap<QDate, MoodDay> m_days;
  QMap<QDate, QDateTime> m_latestWriting;
  QDate m_reportStart;
};
