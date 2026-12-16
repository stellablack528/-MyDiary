#include "MoodHistory.h"
#include "DiaryEntry.h"

#include <QJsonArray>
#include <QSet>
#include <algorithm>

namespace {
QDate monthOf(const QDate& date) {
  return QDate(date.year(), date.month(), 1);
}

QString marker(const QString& emoji, const QString& legacy) {
  const QString value = DiaryEntry::displayMood(emoji.trimmed(), legacy);
  return value == QStringLiteral("☀") ? QStringLiteral("☀️") : value;
}
}

QJsonObject MoodMonth::toJson() const {
  return {{QStringLiteral("recordedDays"), recordedDays},
          {QStringLiteral("topMoodDays"), topMoodDays},
          {QStringLiteral("topMoods"), QJsonArray::fromStringList(topMoods)},
          {QStringLiteral("latestWriting"), latestWriting.toString(Qt::ISODate)}};
}

MoodMonth MoodMonth::fromJson(const QJsonObject& json) {
  MoodMonth month;
  month.recordedDays = json.value(QStringLiteral("recordedDays")).toInt();
  month.topMoodDays = json.value(QStringLiteral("topMoodDays")).toInt();
  for (const auto& mood : json.value(QStringLiteral("topMoods")).toArray()) month.topMoods.append(mood.toString());
  month.latestWriting = QDateTime::fromString(json.value(QStringLiteral("latestWriting")).toString(), Qt::ISODate);
  return month;
}

void MoodHistory::add(const QDate& date, const QString& emoji, const QString& legacy, const QDateTime& createdAt) {
  if (!date.isValid()) return;
  auto& day = m_days[date];
  ++day.entries;
  if (day.emoji.isEmpty()) day.emoji = marker(emoji, legacy);
  if (!createdAt.isValid()) return;
  const QDateTime local = createdAt.toOffsetFromUtc(8 * 3600);
  auto& latest = m_latestWriting[monthOf(local.date())];
  if (!latest.isValid() || local.time() > latest.time() ||
      (local.time() == latest.time() && local.date() > latest.date())) latest = local;
}

QList<QDate> MoodHistory::months() const {
  QSet<QDate> unique;
  for (auto it = m_days.cbegin(); it != m_days.cend(); ++it) unique.insert(monthOf(it.key()));
  for (auto it = m_latestWriting.cbegin(); it != m_latestWriting.cend(); ++it) unique.insert(it.key());
  auto months = unique.values();
  std::ranges::sort(months);
  return months;
}

int MoodHistory::firstYear(int fallback) const {
  const auto monthsWithEntries = months();
  if (m_reportStart.isValid()) fallback = qMin(fallback, m_reportStart.year());
  return monthsWithEntries.isEmpty() ? fallback : qMin(fallback, monthsWithEntries.constFirst().year());
}

MoodMonth MoodHistory::summarize(const QDate& month) const {
  MoodMonth result;
  if (!month.isValid()) return result;
  const QDate start = monthOf(month);
  const QDate end = start.addMonths(1);
  result.latestWriting = m_latestWriting.value(start);
  QMap<QString, int> counts;
  for (auto it = m_days.lowerBound(start); it != m_days.cend() && it.key() < end; ++it) {
    ++result.recordedDays;
    if (!it->emoji.isEmpty()) ++counts[it->emoji];
  }
  for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
    if (it.value() > result.topMoodDays) {
      result.topMoodDays = it.value();
      result.topMoods.clear();
    }
    if (it.value() == result.topMoodDays) result.topMoods.append(it.key());
  }
  return result;
}
