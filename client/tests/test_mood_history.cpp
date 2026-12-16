#include "../src/database/Database.h"

#include <QCoreApplication>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
  if (condition) return;
  std::cerr << message << '\n';
  std::exit(EXIT_FAILURE);
}

DiaryEntry add(Database& database, const QString& date, const QString& createdAt,
               const QString& emoji = {}, const QString& legacy = {}, bool capsule = false) {
  DiaryEntry entry;
  entry.date = date;
  entry.moodEmoji = emoji;
  entry.mood = legacy;
  entry.body = QStringLiteral("test diary content");
  if (capsule) {
    entry.unlockOn = QStringLiteral("2024-06-01");
    entry.capsuleEnvelope = QStringLiteral("unused-by-statistics");
  }
  require(!database.createEntry(entry).isEmpty(), "seed entry");
  QSqlQuery stamp;
  require(stamp.prepare(QStringLiteral("UPDATE entries SET created_at = ? WHERE id = ?")), "prepare fixture");
  stamp.addBindValue(createdAt);
  stamp.addBindValue(entry.id);
  require(stamp.exec(), "set creation time");
  return entry;
}
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  QTemporaryDir temp;
  require(temp.isValid(), "temporary directory");
  auto& db = Database::instance();
  require(db.open(temp.path()), "open local SQLite");
  require(db.migrate(), "idempotent migration");
  const QDate february(2024, 2, 1);
  const QDate leapDay(2024, 2, 29);
  const QDate march(2024, 3, 1);

  add(db, "2024-02-28", "2024-02-28T15:15:00Z", {}, "calm");
  add(db, "2024-02-28", "2024-02-28T15:57:00Z");
  const DiaryEntry leapLetter = add(db, "2024-02-29", "2024-02-29T12:44:00Z", "🌿", {}, true);
  add(db, "2024-02-29", "2024-02-29T09:04:00Z", "🌙");
  const DiaryEntry febEarly = add(db, "2024-02-02", "2024-02-02T14:11:00Z", "🌙");
  add(db, "2024-03-01", "2024-02-29T18:15:00Z", "🙂");
  require(db.saveScrapbookForDate("2024-02-20", "[]"), "seed scrapbook, without diary");
  MoodHistory history;

  require(db.refreshMoodHistory(leapDay, history), "refresh during the month");
  require(!db.moodReport(february).has_value(), "current month must stay live");
  require(history.day(leapDay).entries == 2 && history.day(leapDay).emoji == QStringLiteral("🌿"),
          "sealed letter metadata and latest marked mood");
  require(history.day(march).entries == 0, "future-dated records excluded");
  require(history.day(QDate(2024, 2, 20)).entries == 0, "scrapbook-only row excluded");

  require(db.refreshMoodHistory(march, history), "refresh after month boundary");
  auto report = db.moodReport(february);
  require(bool(report), "month rolls over into a persisted report");
  require(report->recordedDays == 3, "count distinct diary dates including leap day");
  require(report->topMoodDays == 2 && report->topMoods == QStringList{QStringLiteral("🌿")}, "daily mood tally");
  require(report->latestWriting.date() == QDate(2024, 2, 28) &&
          report->latestWriting.time() == QTime(23, 57), "latest local wall-clock writing time");
  require(history.summarize(march).latestWriting.time() == QTime(2, 15), "UTC to UTC+08 month transition");
  require(!db.moodReport(march).has_value(), "only elapsed reports stored");

  require(db.deleteEntry(leapLetter.id, leapLetter.revision), "delete historical record");
  require(db.refreshMoodHistory(march, history), "refresh after deletion");
  report = db.moodReport(february);
  require(report && report->topMoodDays == 2 && report->topMoods == QStringList{QStringLiteral("🌙")},
          "historical deletion changes the daily marker");
  require(db.deleteEntry(febEarly.id, febEarly.revision), "delete custom mood record");
  require(db.refreshMoodHistory(march, history), "refresh ties");
  report = db.moodReport(february);
  require(report && report->recordedDays == 2 && report->topMoodDays == 1 && report->topMoods.size() == 2,
          "tied moods are retained");
  require(db.refreshMoodHistory(QDate(2024, 6, 1), history), "refresh after two missed rollovers");
  const auto april = db.moodReport(QDate(2024, 4, 1));
  const auto may = db.moodReport(QDate(2024, 5, 1));
  require(april && may && april->recordedDays == 0 && may->recordedDays == 0, "backfill quiet elapsed months");
  require(db.moodReport(february).has_value(), "previous reports survive later rollovers");
  db.close();
  std::cout << "PASS: leap year, daily moods, sealed metadata, local timestamps, month rollover and historic edits\n";
}
