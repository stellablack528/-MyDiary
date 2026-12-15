#include "CapsuleVault.h"
#include "ApiClient.h"
#include "crypto/AesGcm.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimeZone>

namespace {
QByteArray encode(const QJsonObject& data) {
  return QJsonDocument(data).toJson(QJsonDocument::Compact);
}

std::string_view byteView(const QByteArray& bytes) {
  return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

QByteArray bytes(const std::string& data) {
  return QByteArray(data.data(), static_cast<qsizetype>(data.size()));
}

qint64 unlockAt(const QString& date) {
  const auto day = QDate::fromString(date, Qt::ISODate);
  return day.isValid() ? day.startOfDay(QTimeZone(8 * 3600)).toSecsSinceEpoch() : 0;
}

QByteArray bodyContext(const DiaryEntry& entry, const QUrl& origin) {
  return "soulharbor:capsule-body:v1:" + entry.id.toLatin1() + ":" + entry.unlockOn.toLatin1() + ":" + origin.toEncoded();
}

QJsonObject envelope(const DiaryEntry& entry) {
  return QJsonDocument::fromJson(entry.capsuleEnvelope.toUtf8()).object();
}

bool lowerHex(const QString& value, qsizetype size) {
  static const QRegularExpression hex(QStringLiteral("\\A[0-9a-f]+\\z"));
  return value.size() == size && hex.match(value).hasMatch();
}
}

QByteArray capsule::fingerprint(const DiaryEntry& entry, const QUrl& origin) {
  return QCryptographicHash::hash(encode({
    {"origin", origin.toString(QUrl::FullyEncoded)}, {"unlockOn", entry.unlockOn}, {"date", entry.date},
    {"title", entry.title}, {"body", entry.body}, {"paper", entry.paper},
    {"mood", entry.mood}, {"emoji", entry.moodEmoji}
  }), QCryptographicHash::Sha256);
}

std::optional<capsule::PendingSeal> capsule::prepare(const DiaryEntry& entry, const QUrl& origin) {
  const auto due = unlockAt(entry.unlockOn);
  if (origin.isEmpty() || due <= 0) return std::nullopt;
  try {
    const auto key = aes_gcm::randomBytes(aes_gcm::keySize);
    PendingSeal pending{entry, QString::fromLatin1(bytes(key).toHex()), fingerprint(entry, origin), due};
    pending.entry.id = QString::fromLatin1(bytes(aes_gcm::randomBytes(16)).toHex());
    const auto plaintext = encode({{"title", entry.title}, {"body", entry.body}});
    const auto packed = aes_gcm::seal(key, byteView(plaintext), byteView(bodyContext(pending.entry, origin)));
    pending.entry.capsuleEnvelope = QString::fromUtf8(encode({
      {"v", 1}, {"origin", origin.toString(QUrl::FullyEncoded)},
      {"claim", QString::fromLatin1(bytes(aes_gcm::randomBytes(32)).toHex())},
      {"ciphertext", QString::fromLatin1(bytes(packed).toBase64())}
    }));
    pending.entry.title.clear();
    pending.entry.body.clear();
    return pending;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

void capsule::deposit(const PendingSeal& pending, QObject* context, std::function<void(QString)> done) {
  const auto data = envelope(pending.entry);
  const auto path = QStringLiteral("/api/v1/capsules/%1/seal").arg(pending.entry.id);
  ApiClient::instance().request("POST", path, {
    {"key", pending.key}, {"claim", data.value("claim")}, {"unlockOn", pending.entry.unlockOn}
  }, context, [expected = pending.unlockAt, done = std::move(done)](const ApiClient::Reply& reply) {
    if (!reply.ok()) {
      done(reply.error == "network" ? QStringLiteral("暂时连不上密钥服务。") : ApiClient::messageFor(reply));
    } else if (reply.data.value("unlockAt").toInteger() != expected) {
      done(QStringLiteral("云端拆信时间无法确认。"));
    } else {
      done({});
    }
  }, false, QUrl(data.value("origin").toString()));
}

void capsule::release(const DiaryEntry& entry, QObject* context,
                      std::function<void(std::optional<OpenedLetter>, QString)> done) {
  const auto data = envelope(entry);
  const auto origin = QUrl(data.value("origin").toString());
  const auto claim = data.value("claim").toString();
  const auto due = unlockAt(entry.unlockOn);
  const auto packed = QByteArray::fromBase64Encoding(data.value("ciphertext").toString().toLatin1(),
                                                     QByteArray::AbortOnBase64DecodingErrors);
  if (data.value("v").toInt() != 1 || origin.isEmpty() || !lowerHex(entry.id, 32) ||
      !lowerHex(claim, 64) || due <= 0 || !packed || packed.decoded.size() > 512 * 1024) {
    done(std::nullopt, QStringLiteral("本地加密信件的格式无法读取。"));
    return;
  }
  const auto path = QStringLiteral("/api/v1/capsules/%1/release").arg(entry.id);
  ApiClient::instance().request("POST", path, {{"claim", claim}}, context,
    [due, packed = packed.decoded, aad = bodyContext(entry, origin), done = std::move(done)](const ApiClient::Reply& reply) {
      if (!reply.ok()) {
        done(std::nullopt, reply.error == "network" ? QStringLiteral("暂时连不上原密钥服务，信件仍保留在本机。") : ApiClient::messageFor(reply));
        return;
      }
      const auto encodedKey = reply.data.value("key").toString();
      const auto utcMs = reply.data.value("utcMs").toInteger();
      if (!lowerHex(encodedKey, 64) || reply.data.value("unlockAt").toInteger() != due ||
          utcMs < due * 1000) {
        done(std::nullopt, QStringLiteral("云端密钥或拆信时间无法确认。"));
        return;
      }
      const auto key = QByteArray::fromHex(encodedKey.toLatin1());
      const auto plain = aes_gcm::open(byteView(key), byteView(packed), byteView(aad));
      const auto letter = plain ? QJsonDocument::fromJson(bytes(*plain)).object() : QJsonObject();
      if (!letter.value("body").isString() || !letter.value("title").isString()) {
        done(std::nullopt, QStringLiteral("信件的加密校验失败，原始信件已保留。"));
        return;
      }
      done(OpenedLetter{letter.value("title").toString(), letter.value("body").toString(),
                         QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::utc())}, {});
    }, false, origin);
}
