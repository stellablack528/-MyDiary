#include "Database.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QTimeZone>
#include <QUuid>

Database& Database::instance() {
  static Database db;
  return db;
}

QString Database::defaultDataDir() {
  if (qEnvironmentVariableIsSet("SOUL_HARBOR_DATA"))
    return QString::fromLocal8Bit(qgetenv("SOUL_HARBOR_DATA"));
#if defined(SOUL_HARBOR_DATA_DIR)
  const QString projectData = QStringLiteral(SOUL_HARBOR_DATA_DIR);
  if (QFileInfo::exists(QDir(projectData).filePath(QStringLiteral("diary.sqlite")))) return projectData;
#endif
  return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/diary");
}

void Database::refreshToday() {
  QTimeZone tz("Asia/Shanghai");
  if (!tz.isValid()) tz = QTimeZone::systemTimeZone();
  m_today = QDateTime::currentDateTime().toTimeZone(tz).toString(QStringLiteral("yyyy-MM-dd"));
}

QString Database::today() {
  refreshToday();
  return m_today;
}

bool Database::refreshMoodHistory(const QDate& today, MoodHistory& history) {
  if (!today.isValid()) return false;
  QSqlQuery q(m_db);
  if (!q.exec(QStringLiteral("BEGIN IMMEDIATE"))) {
    m_lastError = q.lastError().text();
    return false;
  }
  const auto rollback = [&] {
    m_lastError = q.lastError().text();
    QSqlQuery(m_db).exec(QStringLiteral("ROLLBACK"));
    return false;
  };
  q.prepare(QStringLiteral(
    "SELECT date, mood_emoji, mood, created_at FROM entries WHERE date <= ? AND NOT ("
    " title = ? AND trim(body) = '' AND trim(mood) = '' AND trim(mood_emoji) = ''"
    " AND length(COALESCE(scrapbook_json, '')) > 0 AND length(COALESCE(unlock_on, '')) = 0)"
    " ORDER BY julianday(created_at) DESC, id DESC"));
  q.addBindValue(today.toString(Qt::ISODate));
  q.addBindValue(QStringLiteral("手账"));
  if (!q.exec()) return rollback();
  MoodHistory fresh;
  while (q.next()) {
    QDateTime stamp = QDateTime::fromString(q.value(3).toString(), Qt::ISODate);
    if (stamp.isValid() && stamp.timeSpec() == Qt::LocalTime)
      stamp = QDateTime(stamp.date(), stamp.time(), QTimeZone(0));
    fresh.add(QDate::fromString(q.value(0).toString(), Qt::ISODate),
              q.value(1).toString(), q.value(2).toString(), stamp);
  }
  if (q.lastError().isValid()) return rollback();
  q.finish();

  const QDate current(today.year(), today.month(), 1);
  QDate first = current.addMonths(-1);
  const auto months = fresh.months();
  if (!months.isEmpty()) first = qMin(first, months.constFirst());
  if (!q.exec(QStringLiteral("SELECT MIN(month) FROM mood_month_reports")) || !q.next()) return rollback();
  const QDate archived = QDate::fromString(q.value(0).toString() + QStringLiteral("-01"), Qt::ISODate);
  if (archived.isValid()) first = qMin(first, archived);
  q.finish();
  fresh.setReportStart(first);

  q.prepare(QStringLiteral(
    "INSERT INTO mood_month_reports(month, summary) VALUES (?, ?)"
    " ON CONFLICT(month) DO UPDATE SET summary = excluded.summary WHERE summary <> excluded.summary"));
  for (QDate month = first; month < current; month = month.addMonths(1)) {
    q.bindValue(0, month.toString(QStringLiteral("yyyy-MM")));
    q.bindValue(1, QString::fromUtf8(QJsonDocument(fresh.summarize(month).toJson()).toJson(QJsonDocument::Compact)));
    if (!q.exec()) return rollback();
  }
  if (!q.exec(QStringLiteral("COMMIT"))) return rollback();
  history = std::move(fresh);
  return true;
}

std::optional<MoodMonth> Database::moodReport(const QDate& month) {
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("SELECT summary FROM mood_month_reports WHERE month = ?"));
  q.addBindValue(month.toString(QStringLiteral("yyyy-MM")));
  if (!q.exec()) {
    m_lastError = q.lastError().text();
    return std::nullopt;
  }
  if (!q.next()) return std::nullopt;
  const auto json = QJsonDocument::fromJson(q.value(0).toString().toUtf8());
  if (!json.isObject()) return std::nullopt;
  return MoodMonth::fromJson(json.object());
}

static QString nowIso() {
  return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

// 空字符串按 NULL 写入，保持与 Web 版(节点 SQLite)字段兼容
static QVariant dbStr(const QString& s) { return s.isEmpty() ? QVariant() : QVariant(s); }
// 归一化 NOT NULL 文本列：null QString 会被 Qt SQLite 驱动写成 NULL，这里强制为非 null 空串
static QString nnStr(const QString& s) { return s.isNull() ? QStringLiteral("") : s; }

bool Database::open(const QString& dirPath) {
  QDir dir(dirPath);
  if (!dir.exists()) dir.mkpath(QStringLiteral("."));
  const QString file = dir.filePath(QStringLiteral("diary.sqlite"));
  m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
  m_db.setDatabaseName(file);
  if (!m_db.open()) {
    m_lastError = m_db.lastError().text();
    return false;
  }
  QSqlQuery(m_db).exec(QStringLiteral("PRAGMA journal_mode = WAL;"));
  QSqlQuery(m_db).exec(QStringLiteral("PRAGMA busy_timeout = 3000;"));
  if (!migrate()) {
    close();
    return false;
  }
  refreshToday();
  return true;
}

void Database::close() {
  if (m_db.isOpen()) m_db.close();
}

bool Database::migrate() {
  QSqlQuery q(m_db);
  if (!q.exec(QStringLiteral("BEGIN IMMEDIATE"))) {
    m_lastError = q.lastError().text();
    return false;
  }
  const auto rollback = [&] {
    m_lastError = q.lastError().text();
    QSqlQuery(m_db).exec(QStringLiteral("ROLLBACK"));
    return false;
  };
  if (!q.exec(QStringLiteral(
    "CREATE TABLE IF NOT EXISTS entries ("
    " id TEXT PRIMARY KEY,"
    " date TEXT NOT NULL,"
    " title TEXT NOT NULL,"
    " body TEXT NOT NULL,"
    " mood TEXT NOT NULL,"
    " unlock_on TEXT,"
    " opened_at TEXT,"
    " created_at TEXT NOT NULL,"
    " updated_at TEXT NOT NULL,"
    " revision INTEGER NOT NULL DEFAULT 1,"
    " visibility TEXT NOT NULL DEFAULT 'PRIVATE',"
    " notebook_id TEXT,"
    " scrapbook_json TEXT,"
    " mood_emoji TEXT NOT NULL DEFAULT '',"
    " diary_paper TEXT NOT NULL DEFAULT 'plain'"
    ")"))) return rollback();
  if (!q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS entries_date ON entries (date DESC, created_at DESC);")))
    return rollback();

  // 增量迁移：补齐 Web 版旧表缺少的三列
  QSet<QString> cols;
  if (!q.exec(QStringLiteral("PRAGMA table_info(entries)"))) return rollback();
  while (q.next()) cols.insert(q.value(1).toString());
  const auto ensureColumn = [&](const char* name, const char* ddl) {
    return cols.contains(QLatin1String(name)) ||
      q.exec(QStringLiteral("ALTER TABLE entries ADD COLUMN ") + QLatin1String(ddl));
  };
  if (!ensureColumn("visibility", "visibility TEXT NOT NULL DEFAULT 'PRIVATE'") ||
      !ensureColumn("notebook_id", "notebook_id TEXT") ||
      !ensureColumn("scrapbook_json", "scrapbook_json TEXT") ||
      !ensureColumn("mood_emoji", "mood_emoji TEXT NOT NULL DEFAULT ''") ||
      !ensureColumn("diary_paper", "diary_paper TEXT NOT NULL DEFAULT 'plain'") ||
      !ensureColumn("capsule_envelope", "capsule_envelope TEXT") ||
      !q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS sync_outbox ("
        " client_msg_id TEXT NOT NULL UNIQUE, origin TEXT NOT NULL, guest_id TEXT NOT NULL,"
        " book_id TEXT NOT NULL, note INTEGER NOT NULL, payload BLOB NOT NULL, created_at INTEGER NOT NULL,"
        " revision INTEGER NOT NULL DEFAULT 1, state TEXT NOT NULL DEFAULT 'pending',"
        " error TEXT NOT NULL DEFAULT '', server_id INTEGER NOT NULL DEFAULT 0,"
        " next_attempt INTEGER NOT NULL DEFAULT 0)")) ||
      !q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS sync_outbox_scope"
        " ON sync_outbox(origin, guest_id, book_id, state)")) ||
      !q.exec(QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS sync_outbox_pending_turn"
        " ON sync_outbox(origin, guest_id, book_id) WHERE note = 0 AND state = 'pending'")) ||
      !q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS capsule_replies ("
        " capsule_id TEXT PRIMARY KEY REFERENCES entries(id),"
        " body TEXT NOT NULL, mood_emoji TEXT NOT NULL, created_at TEXT NOT NULL,"
        " revision INTEGER NOT NULL DEFAULT 1)")) ||
      !q.exec(QStringLiteral(
        "CREATE TRIGGER IF NOT EXISTS delete_capsule_reply AFTER DELETE ON entries"
        " BEGIN DELETE FROM capsule_replies WHERE capsule_id = OLD.id; END")) ||
      !q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS mood_month_reports ("
        " month TEXT PRIMARY KEY, summary TEXT NOT NULL)")) ||
      !q.exec(QStringLiteral("COMMIT"))) return rollback();
  return true;
}

DiaryEntry Database::rowToEntry(QSqlQuery& q) const {
  const QSqlRecord columns = q.record();
  const auto optionalText = [&q, &columns](const char* name) {
    const int index = columns.indexOf(QLatin1String(name));
    return index >= 0 ? q.value(index).toString() : QString();
  };
  DiaryEntry e;
  e.id = q.value("id").toString();
  e.date = q.value("date").toString();
  e.title = q.value("title").toString();
  e.body = optionalText("body");
  e.mood = q.value("mood").toString();
  e.moodEmoji = optionalText("mood_emoji");
  const QString paper = optionalText("diary_paper");
  if (!paper.isEmpty()) e.paper = paper;
  e.unlockOn = q.value("unlock_on").toString();
  e.openedAt = q.value("opened_at").toString();
  e.capsuleEnvelope = optionalText("capsule_envelope");
  const int protectedColumn = columns.indexOf(QStringLiteral("has_capsule_envelope"));
  if (protectedColumn >= 0) e.hasCapsuleEnvelope = q.value(protectedColumn).toBool();
  e.createdAt = q.value("created_at").toString();
  e.updatedAt = q.value("updated_at").toString();
  e.revision = q.value("revision").toInt();
  e.visibility = q.value("visibility").toString();
  e.notebookId = q.value("notebook_id").toString();
  e.scrapbookJson = optionalText("scrapbook_json");
  e.preview = optionalText("preview");
  DiaryEntry::derive(e, m_today);
  return e;
}

QVector<DiaryEntry> Database::listEntries() {
  refreshToday();
  QVector<DiaryEntry> out;
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "SELECT id, date, title, mood, unlock_on, opened_at, created_at, updated_at, revision,"
    " visibility, notebook_id, mood_emoji, diary_paper, capsule_envelope IS NOT NULL AS has_capsule_envelope,"
    " CASE WHEN unlock_on IS NULL OR opened_at IS NOT NULL THEN substr(body,1,180) END AS preview"
    " FROM entries ORDER BY date DESC, created_at DESC, id DESC"));
  if (q.exec()) while (q.next()) out.append(rowToEntry(q));
  else m_lastError = q.lastError().text();
  return out;
}

QVector<DiaryEntry> Database::search(const QString& query) {
  refreshToday();
  QVector<DiaryEntry> out;
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "SELECT id, date, title, mood, unlock_on, opened_at, created_at, updated_at, revision,"
    " visibility, notebook_id, mood_emoji, diary_paper, capsule_envelope IS NOT NULL AS has_capsule_envelope,"
    " CASE WHEN unlock_on IS NULL OR opened_at IS NOT NULL THEN substr(body,1,180) END AS preview"
    " FROM entries WHERE instr(lower(title), lower(?)) > 0"
    " OR ((unlock_on IS NULL OR opened_at IS NOT NULL) AND instr(lower(body), lower(?)) > 0)"
    " ORDER BY date DESC, created_at DESC, id DESC"));
  q.addBindValue(query);
  q.addBindValue(query);
  if (q.exec()) while (q.next()) out.append(rowToEntry(q));
  else m_lastError = q.lastError().text();
  return out;
}

DiaryEntry Database::getEntry(const QString& id) {
  refreshToday();
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("SELECT * FROM entries WHERE id = ?"));
  q.addBindValue(id);
  if (q.exec() && q.next()) return rowToEntry(q);
  return DiaryEntry();
}

DiaryEntry Database::firstEntryOn(const QString& date) {
  refreshToday();
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("SELECT * FROM entries WHERE date = ? ORDER BY created_at DESC, id DESC LIMIT 1"));
  q.addBindValue(date);
  if (q.exec() && q.next()) return rowToEntry(q);
  return DiaryEntry();
}

QString Database::createEntry(DiaryEntry& entry) {
  if (entry.isEncryptedCapsule() && (entry.capsuleEnvelope.isEmpty() || entry.unlockOn.isEmpty())) {
    m_lastError = QStringLiteral("加密胶囊缺少封存信息。");
    return {};
  }
  if (entry.id.isEmpty()) entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  entry.createdAt = nowIso();
  entry.updatedAt = entry.createdAt;
  entry.revision = 1;
  if (entry.visibility.isEmpty()) entry.visibility = QStringLiteral("PRIVATE");

  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "INSERT INTO entries (id,date,title,body,mood,unlock_on,opened_at,created_at,updated_at,revision,"
    "visibility,notebook_id,scrapbook_json,mood_emoji,diary_paper,capsule_envelope)"
    " VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"));
  q.addBindValue(entry.id);
  q.addBindValue(entry.date);
  q.addBindValue(entry.isEncryptedCapsule() ? QStringLiteral("") : nnStr(entry.title));
  q.addBindValue(entry.isEncryptedCapsule() ? QStringLiteral("") : nnStr(entry.body));
  q.addBindValue(nnStr(entry.mood));
  q.addBindValue(dbStr(entry.unlockOn));
  q.addBindValue(dbStr(entry.openedAt));
  q.addBindValue(entry.createdAt);
  q.addBindValue(entry.updatedAt);
  q.addBindValue(entry.revision);
  q.addBindValue(entry.visibility);
  q.addBindValue(dbStr(entry.notebookId));
  q.addBindValue(dbStr(entry.scrapbookJson));
  q.addBindValue(nnStr(entry.moodEmoji));
  q.addBindValue(entry.paper.isEmpty() ? QStringLiteral("plain") : entry.paper);
  q.addBindValue(dbStr(entry.capsuleEnvelope));
  if (!q.exec()) {
    m_lastError = q.lastError().text();
    return QString();
  }
  return entry.id;
}

bool Database::updateEntry(const DiaryEntry& entry) {
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "UPDATE entries SET date = ?, title = ?, body = ?, mood = ?, mood_emoji = ?, diary_paper = ?,"
    " updated_at = ?, revision = revision + 1"
    " WHERE id = ? AND revision = ? AND capsule_envelope IS NULL"));
  q.addBindValue(entry.date);
  q.addBindValue(entry.title);
  q.addBindValue(nnStr(entry.body));
  q.addBindValue(nnStr(entry.mood));
  q.addBindValue(nnStr(entry.moodEmoji));
  q.addBindValue(entry.paper.isEmpty() ? QStringLiteral("plain") : entry.paper);
  q.addBindValue(nowIso());
  q.addBindValue(entry.id);
  q.addBindValue(entry.revision);
  if (!q.exec()) { m_lastError = q.lastError().text(); return false; }
  return q.numRowsAffected() > 0;
}

bool Database::updateScrapbook(const QString& id, const QString& json) {
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "UPDATE entries SET scrapbook_json = ?, updated_at = ?, revision = revision + 1 WHERE id = ?"));
  q.addBindValue(dbStr(json));
  q.addBindValue(nowIso());
  q.addBindValue(id);
  if (!q.exec()) { m_lastError = q.lastError().text(); return false; }
  return q.numRowsAffected() > 0;
}

bool Database::saveScrapbookForDate(const QString& date, const QString& json) {
  DiaryEntry existing = firstEntryOn(date);
  if (!existing.id.isEmpty()) return updateScrapbook(existing.id, json);
  DiaryEntry e;
  e.date = date;
  e.title = QStringLiteral("手账");
  e.scrapbookJson = json;
  return !createEntry(e).isEmpty();
}

bool Database::deleteEntry(const QString& id, int revision) {
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("DELETE FROM entries WHERE id = ? AND revision = ?"));
  q.addBindValue(id);
  q.addBindValue(revision);
  if (!q.exec()) { m_lastError = q.lastError().text(); return false; }
  return q.numRowsAffected() > 0;
}

bool Database::getCapsuleReply(const QString& capsuleId, CapsuleReply& reply) {
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "SELECT r.body, r.mood_emoji, r.created_at, r.revision FROM capsule_replies r"
    " JOIN entries e ON e.id = r.capsule_id WHERE e.id = ?"
    " AND length(e.unlock_on) > 0 AND length(e.opened_at) > 0"));
  q.addBindValue(capsuleId);
  if (!q.exec()) {
    m_lastError = q.lastError().text();
    return false;
  }
  reply = {};
  if (q.next())
    reply = {q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toInt()};
  return true;
}

bool Database::saveCapsuleReply(const QString& capsuleId, CapsuleReply& reply) {
  if (reply.body.trimmed().isEmpty() || reply.body.size() > 50000 || reply.moodEmoji.size() > 64) {
    m_lastError = QStringLiteral("请写入 1 到 50,000 字的回信。");
    return false;
  }

  QSqlQuery q(m_db);
  const QString createdAt = reply.revision ? reply.createdAt : nowIso();
  if (!reply.revision) {
    q.prepare(QStringLiteral(
      "INSERT INTO capsule_replies(capsule_id, body, mood_emoji, created_at)"
      " SELECT id, ?, ?, ? FROM entries WHERE id = ?"
      " AND length(unlock_on) > 0 AND length(opened_at) > 0"
      " ON CONFLICT(capsule_id) DO NOTHING"));
    q.addBindValue(reply.body);
    q.addBindValue(nnStr(reply.moodEmoji));
    q.addBindValue(createdAt);
    q.addBindValue(capsuleId);
  } else {
    q.prepare(QStringLiteral(
      "UPDATE capsule_replies SET body = ?, mood_emoji = ?, revision = revision + 1"
      " WHERE capsule_id = ? AND revision = ? AND EXISTS (SELECT 1 FROM entries"
      " WHERE id = capsule_id AND length(unlock_on) > 0 AND length(opened_at) > 0)"));
    q.addBindValue(reply.body);
    q.addBindValue(nnStr(reply.moodEmoji));
    q.addBindValue(capsuleId);
    q.addBindValue(reply.revision);
  }
  if (!q.exec()) {
    m_lastError = q.lastError().text();
    return false;
  }
  if (q.numRowsAffected() != 1) {
    m_lastError = QStringLiteral("原信当前不可回信，或回信已在另一个窗口修改。");
    return false;
  }
  reply.createdAt = createdAt;
  ++reply.revision;
  return true;
}

bool Database::openCapsule(const QString& id, const QDateTime& verifiedUtc, const QString& expectedEnvelope) {
  if (!verifiedUtc.isValid()) return false;
  QTimeZone zone("Asia/Shanghai");
  if (!zone.isValid()) zone = QTimeZone(8 * 3600);
  const auto verifiedDay = verifiedUtc.toTimeZone(zone).date().toString(Qt::ISODate);
  const auto timestamp = verifiedUtc.toUTC().toString(Qt::ISODate);
  QSqlQuery q(m_db);
  q.prepare(QStringLiteral(
    "UPDATE entries SET opened_at = ?, updated_at = ?, revision = revision + 1"
    " WHERE id = ? AND opened_at IS NULL AND unlock_on IS NOT NULL AND unlock_on <> '' AND unlock_on <= ? AND capsule_envelope IS ?"));
  q.addBindValue(timestamp);
  q.addBindValue(timestamp);
  q.addBindValue(id);
  q.addBindValue(verifiedDay);
  q.addBindValue(dbStr(expectedEnvelope));
  if (!q.exec()) { m_lastError = q.lastError().text(); return false; }
  return q.numRowsAffected() > 0;
}
