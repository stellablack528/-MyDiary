#include "SyncWorker.h"
#include "ApiClient.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>

namespace {
qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
QString origin(const ApiClient& api) { return api.server().toString(QUrl::FullyEncoded); }

SyncWorker::Item readItem(const QSqlQuery& row) {
  return {row.value(0).toString(), row.value(1).toString(), row.value(2).toBool(),
    QJsonDocument::fromJson(row.value(3).toByteArray()).object(), row.value(4).toLongLong(),
    row.value(5).toInt(), row.value(6).toString(), row.value(7).toString(),
    row.value(8).toLongLong(), row.value(9).toLongLong()};
}
constexpr auto columns = "client_msg_id, book_id, note, payload, created_at, revision, state, error, server_id, next_attempt";
}

SyncWorker::SyncWorker(ApiClient& api, QObject* parent) : QObject(parent), m_api(api) {
  m_timer.setInterval(1500);
  connect(&m_timer, &QTimer::timeout, this, &SyncWorker::pump);
  connect(&api, &ApiClient::contextChanged, this, &SyncWorker::pump);
  connect(&api, &ApiClient::credentialsChanged, this, &SyncWorker::pump);
  m_timer.start();
  QTimer::singleShot(0, this, &SyncWorker::pump);
}

bool SyncWorker::enqueue(const QString& book, bool note, QJsonObject data) {
  if (!m_api.signedIn() || book.isEmpty()) return false;
  const auto operation = QUuid::createUuid().toString(QUuid::Id128);
  data.insert("operationId", operation);
  QSqlQuery query;
  query.prepare("INSERT INTO sync_outbox(client_msg_id, origin, guest_id, book_id, note, payload, created_at)"
                " VALUES(?, ?, ?, ?, ?, ?, ?)");
  query.addBindValue(operation);
  query.addBindValue(origin(m_api));
  query.addBindValue(m_api.guestId());
  query.addBindValue(book);
  query.addBindValue(note);
  query.addBindValue(QJsonDocument(data).toJson(QJsonDocument::Compact));
  query.addBindValue(now());
  if (!query.exec()) return false;
  emit changed(book);
  QTimer::singleShot(0, this, &SyncWorker::pump);
  return true;
}

QVector<SyncWorker::Item> SyncWorker::items(const QString& book) const {
  QVector<Item> items;
  if (!m_api.signedIn() || book.isEmpty()) return items;
  QSqlQuery query;
  query.prepare(QStringLiteral("SELECT %1 FROM sync_outbox WHERE origin = ? AND guest_id = ? AND book_id = ?"
                 " ORDER BY rowid").arg(QLatin1String(columns)));
  query.addBindValue(origin(m_api));
  query.addBindValue(m_api.guestId());
  query.addBindValue(book);
  if (query.exec()) while (query.next()) items.push_back(readItem(query));
  return items;
}

void SyncWorker::observe(const QString& book, const QString& operation, qint64 serverId) {
  if (serverId <= 0) return;
  QSqlQuery query;
  query.prepare("DELETE FROM sync_outbox WHERE origin = ? AND guest_id = ? AND book_id = ?"
                " AND (client_msg_id = ? OR server_id = ?)");
  query.addBindValue(origin(m_api));
  query.addBindValue(m_api.guestId());
  query.addBindValue(book);
  query.addBindValue(operation.isNull() ? QStringLiteral("") : operation);
  query.addBindValue(serverId);
  if (!query.exec()) emit storageError();
}

bool SyncWorker::discardRejected(const QString& operation) {
  QSqlQuery query;
  query.prepare("DELETE FROM sync_outbox WHERE origin = ? AND guest_id = ? AND client_msg_id = ? AND state = 'rejected'");
  query.addBindValue(origin(m_api));
  query.addBindValue(m_api.guestId());
  query.addBindValue(operation);
  return query.exec();
}

void SyncWorker::networkRestored() {
  if (!m_api.signedIn()) return;
  QSqlQuery query;
  query.prepare("UPDATE sync_outbox SET next_attempt = 0 WHERE origin = ? AND guest_id = ?"
                " AND state = 'pending' AND error = 'network'");
  query.addBindValue(origin(m_api));
  query.addBindValue(m_api.guestId());
  if (!query.exec()) emit storageError();
  pump();
}

void SyncWorker::pump() {
  if (m_sending || !m_api.signedIn()) return;
  const auto account = m_api.guestId();
  const auto host = origin(m_api);
  QSqlQuery query;
  query.prepare(QStringLiteral("SELECT %1 FROM sync_outbox q WHERE origin = ? AND guest_id = ?"
    " AND state = 'pending' AND next_attempt <= ? AND NOT EXISTS"
    " (SELECT 1 FROM sync_outbox p WHERE p.origin = q.origin AND p.guest_id = q.guest_id"
    " AND p.book_id = q.book_id AND p.state = 'pending' AND p.rowid < q.rowid)"
    " ORDER BY rowid LIMIT 1").arg(QLatin1String(columns)));
  query.addBindValue(host);
  query.addBindValue(account);
  query.addBindValue(now());
  if (!query.exec() || !query.next()) return;
  const auto item = readItem(query);
  query.finish();
  m_sending = true;
  const auto path = item.note ? QStringLiteral("/api/v1/exchange/notes")
    : QStringLiteral("/api/v1/exchange/%1/entries").arg(item.book);
  m_api.request("POST", path, item.data, this, [this, item, account, host](const ApiClient::Reply& reply) {
    m_sending = false;
    const auto id = reply.data.value("id").toInteger();
    const bool accepted = reply.ok() && id > 0;
    const bool temporary = accepted || !reply.status || reply.ok() || reply.status >= 500 ||
      reply.status == 401 || reply.status == 408 || reply.status == 429;
    QString state = accepted ? QStringLiteral("sent") : temporary ? QStringLiteral("pending") : QStringLiteral("rejected");
    auto error = accepted ? QStringLiteral("") : reply.error;
    if (!accepted && error.isEmpty()) error = QStringLiteral("invalid_response");
    const auto delay = std::min(60000, 1000 << std::min(item.revision - 1, 6));
    const auto due = temporary && !accepted ? now() + delay + QRandomGenerator::global()->bounded(500) : 0;
    QSqlQuery update;
    update.prepare("UPDATE sync_outbox SET state = ?, error = ?, server_id = ?, next_attempt = ?, revision = revision + 1"
                   " WHERE client_msg_id = ? AND state = 'pending' AND (revision = ? OR ? = 'sent')");
    update.addBindValue(state);
    update.addBindValue(error);
    update.addBindValue(accepted ? id : 0);
    update.addBindValue(due);
    update.addBindValue(item.id);
    update.addBindValue(item.revision);
    update.addBindValue(state);
    if (!update.exec()) emit storageError();
    else if (account == m_api.guestId() && host == origin(m_api)) {
      emit changed(item.book);
      if (accepted) emit delivered(item.book, item.note);
    }
    QTimer::singleShot(0, this, &SyncWorker::pump);
  });
}
