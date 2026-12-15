#include "ApiClient.h"
#include "../database/Database.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace {
QByteArray protectGuest(QByteArray value, bool encode) {
#ifdef Q_OS_WIN
  DATA_BLOB input{static_cast<DWORD>(value.size()), reinterpret_cast<BYTE*>(value.data())};
  DATA_BLOB output{};
  const BOOL ok = encode
    ? CryptProtectData(&input, L"SoulHarbor exchange", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
    : CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
  if (!ok) return {};
  const QByteArray result(reinterpret_cast<const char*>(output.pbData), output.cbData);
  LocalFree(output.pbData);
  return result;
#else
  Q_UNUSED(encode)
  return value;
#endif
}

bool isHex(const QString& value, int length) {
  static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-f]+\\z"));
  return value.size() == length && pattern.match(value).hasMatch();
}
} // namespace

ApiClient& ApiClient::instance() {
  static auto* client = new ApiClient(QCoreApplication::instance());
  return *client;
}

ApiClient::ApiClient(QObject* parent) : QObject(parent) {
  QSettings settings;
  m_server = parseServer(qEnvironmentVariable("SOUL_HARBOR_SERVER_URL",
    settings.value(QStringLiteral("exchange/server"), QStringLiteral("http://127.0.0.1:8080")).toString()));
  m_profile = qBound(0, settings.value(QStringLiteral("exchange/profile"), 0).toInt(), 1);
  loadGuest(m_profile);
}

QUrl ApiClient::parseServer(const QString& address) {
  QUrl url(address.trimmed(), QUrl::StrictMode);
  const QString host = url.host().toLower();
  const bool loopback = host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost") ||
    host == QStringLiteral("::1");
  if (!url.isValid() || host.isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() ||
      (!url.path().isEmpty() && url.path() != QStringLiteral("/")) ||
      (url.scheme() != QStringLiteral("https") && !(loopback && url.scheme() == QStringLiteral("http")))) {
    return {};
  }
  url.setPath(QString());
  return url;
}

QNetworkRequest ApiClient::eventRequest() const {
  auto address = m_server;
  address.setScheme(address.scheme() == QStringLiteral("https") ? QStringLiteral("wss") : QStringLiteral("ws"));
  address.setPath(QStringLiteral("/api/v1/exchange/events"));
  QNetworkRequest request(address);
  request.setRawHeader("Authorization", "Bearer " + m_guests[m_profile].token);
  return request;
}

bool ApiClient::setServer(const QString& address) {
  const auto url = parseServer(address);
  if (url.isEmpty()) return false;
  if (url == m_server) return true;
  m_server = url;
  QSettings().setValue(QStringLiteral("exchange/server"), url.toString());
  m_guests = {};
  loadGuest(m_profile);
  emit contextChanged();
  return true;
}

void ApiClient::selectProfile(int profile) {
  if (profile < 0 || profile >= int(m_guests.size()) || profile == m_profile) return;
  m_profile = profile;
  QSettings().setValue(QStringLiteral("exchange/profile"), profile);
  if (!signedIn()) loadGuest(profile);
  emit contextChanged();
}

QString ApiClient::guestPath(int profile) const {
  const auto hostKey = QCryptographicHash::hash(m_server.toEncoded(), QCryptographicHash::Sha256).toHex();
  const QString root = Database::defaultDataDir() + QStringLiteral("/exchange-sessions");
  return QDir(root).filePath(QString::fromLatin1(hostKey) + QStringLiteral("-%1.guest").arg(profile));
}

void ApiClient::loadGuest(int profile) {
  m_guests[profile] = {};
  if (m_server.isEmpty()) return;
  QFile file(guestPath(profile));
#ifndef Q_OS_WIN
  const auto shared = QFileDevice::ReadGroup | QFileDevice::WriteGroup |
    QFileDevice::ReadOther | QFileDevice::WriteOther;
  if (file.permissions() & shared) return;
#endif
  if (!file.open(QIODevice::ReadOnly) || file.size() > 8192) return;
  const auto data = QJsonDocument::fromJson(protectGuest(file.readAll(), false)).object();
  const auto token = data.value(QStringLiteral("token")).toString();
  const auto id = data.value(QStringLiteral("guestId")).toString();
  if (isHex(token, 64) && isHex(id, 32)) m_guests[profile] = {id, token.toLatin1()};
}

bool ApiClient::saveGuest(int profile) {
  const auto& entry = m_guests[profile];
  const QJsonObject data{{QStringLiteral("guestId"), entry.id},
    {QStringLiteral("token"), QString::fromLatin1(entry.token)}};
  const auto bytes = protectGuest(QJsonDocument(data).toJson(QJsonDocument::Compact), true);
  const auto path = guestPath(profile);
  if (bytes.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) return false;
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly)) return false;
#ifndef Q_OS_WIN
  if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return false;
#endif
  return file.write(bytes) == bytes.size() && file.commit();
}

void ApiClient::ensureGuest(QObject* context, Handler handler) {
  if (signedIn()) {
    handler({200, {}, {}});
    return;
  }
  const auto origin = m_server;
  if (origin.isEmpty()) {
    handler({0, {}, QStringLiteral("invalid_server")});
    return;
  }
  const auto profile = m_profile;
  const auto path = guestPath(profile);
  // Another local window may already be creating the same identity.
  auto lock = std::make_shared<QLockFile>(path + QStringLiteral(".lock"));
  if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !lock->tryLock()) {
    handler({0, {}, QStringLiteral("guest_locked")});
    return;
  }
  loadGuest(profile);
  if (signedIn()) {
    emit credentialsChanged();
    handler({200, {}, {}});
    return;
  }
  request("POST", QStringLiteral("/api/v1/auth/guest"), {}, this,
    [this, origin, profile, lock, target = QPointer<QObject>(context), handler = std::move(handler)]
    (const Reply& reply) {
      if (m_server != origin) return;
      Reply result = reply;
      if (result.ok()) {
        const auto id = reply.data.value(QStringLiteral("guestId")).toString();
        const auto token = reply.data.value(QStringLiteral("token")).toString();
        if (!isHex(id, 32) || !isHex(token, 64)) {
          result.error = QStringLiteral("invalid_response");
        } else {
          m_guests[profile] = {id, token.toLatin1()};
          result.data = {{QStringLiteral("saved"), saveGuest(profile)}};
          if (m_profile == profile) emit credentialsChanged();
        }
      }
      if (target && m_profile == profile) handler(result);
    }, false);
}

void ApiClient::request(const QByteArray& method, const QString& path, const QJsonObject& data,
                        QObject* context, Handler handler, bool authenticated, const QUrl& publicOrigin) {
  const auto origin = !authenticated && !publicOrigin.isEmpty() ? parseServer(publicOrigin.toString()) : m_server;
  const QUrl url = origin.resolved(QUrl(path));
  if (origin.isEmpty() || url.host() != origin.host() || url.port() != origin.port() ||
      url.scheme() != origin.scheme() || !url.path().startsWith(QStringLiteral("/api/v1/"))) {
    QTimer::singleShot(0, context, [handler = std::move(handler)] {
      handler({0, {}, QStringLiteral("invalid_server")});
    });
    return;
  }
  QNetworkRequest req(url);
  req.setTransferTimeout(6500);
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
  req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
  req.setRawHeader("Accept", "application/json");
  const auto token = authenticated ? m_guests[m_profile].token : QByteArray{};
  const auto sentProfile = m_profile;
  if (!token.isEmpty()) req.setRawHeader("Authorization", "Bearer " + token);
  QNetworkReply* response = nullptr;
  if (method == "GET") {
    response = m_network.get(req);
  } else if (method == "DELETE") {
    response = m_network.deleteResource(req);
  } else {
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    response = m_network.post(req, QJsonDocument(data).toJson(QJsonDocument::Compact));
  }

  struct Buffer { QByteArray bytes; bool oversized = false; };
  auto buffer = std::make_shared<Buffer>();
  const auto collect = [response, buffer] {
    constexpr qint64 limit = 4 * 1024 * 1024;
    const auto remaining = limit - buffer->bytes.size();
    if (response->bytesAvailable() > remaining) {
      buffer->oversized = true;
      return;
    }
    buffer->bytes += response->readAll();
  };
  connect(response, &QNetworkReply::readyRead, response, [response, buffer, collect] {
    collect();
    if (buffer->oversized) response->abort();
  });
  QTimer::singleShot(12000, response, [response] {
    if (response->isRunning()) response->abort();
  });
  connect(response, &QNetworkReply::finished, this,
    [this, response, buffer, collect, origin, sentProfile, token, target = QPointer<QObject>(context),
     handler = std::move(handler)] {
      if (!buffer->oversized && response->isOpen()) collect();
      Reply reply;
      reply.status = response->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      const auto document = QJsonDocument::fromJson(buffer->bytes);
      reply.data = document.object();
      if (buffer->oversized) reply.error = QStringLiteral("invalid_response");
      else if (!reply.status) reply.error = QStringLiteral("network");
      else if (reply.status < 200 || reply.status >= 300) {
        reply.error = reply.data.value(QStringLiteral("error")).toString(QStringLiteral("request_failed"));
      } else if (response->error() != QNetworkReply::NoError) {
        reply.error = QStringLiteral("network");
      } else if (!document.isObject()) {
        reply.error = QStringLiteral("invalid_response");
      }
      response->deleteLater();

      if (reply.status == 401 && !token.isEmpty() && origin == m_server &&
          token == m_guests[sentProfile].token) {
        m_guests[sentProfile] = {};
        // Remove the expired disk identity only if another window did not replace it.
        const auto path = guestPath(sentProfile);
        QLockFile lock(path + QStringLiteral(".lock"));
        if (lock.tryLock()) {
          loadGuest(sentProfile);
          if (m_guests[sentProfile].token == token) {
            QFile::remove(path);
            m_guests[sentProfile] = {};
          }
        }
        if (sentProfile == m_profile) emit contextChanged();
      }
      if (target) handler(reply);
    });
}

QString ApiClient::messageFor(const Reply& reply) {
  static const QHash<QString, QString> errors{
    {QStringLiteral("network"), QStringLiteral("暂时连不上交换服务器，请检查地址或稍后重试。")},
    {QStringLiteral("invalid_server"), QStringLiteral("服务器地址应使用 HTTPS。本机联调可用 http://127.0.0.1:8080。")},
    {QStringLiteral("invalid_response"), QStringLiteral("服务器回复无法读取。")},
    {QStringLiteral("invalid_token"), QStringLiteral("访客身份已失效，请重新启用账号。")},
    {QStringLiteral("guest_locked"), QStringLiteral("访客身份暂时无法保存，可能正在另一个窗口启用。")},
    {QStringLiteral("invalid_invite_format"), QStringLiteral("邀请码是 6 位数字。")},
    {QStringLiteral("invite_unavailable"), QStringLiteral("这个邀请码已过期、已被使用，或属于当前账号。")},
    {QStringLiteral("not_your_turn"), QStringLiteral("这一回合轮到对方写日记。")},
    {QStringLiteral("waiting_for_partner"), QStringLiteral("等对方加入后就能写日记了。")},
    {QStringLiteral("anonymous_content_blocked"), QStringLiteral("匿名交换暂不接收这段内容。正文仍保存在发件箱，可以复制后调整。")},
    {QStringLiteral("capsule_requires_tls"), QStringLiteral("密钥服务需要 HTTPS 或本机回环转发。")},
    {QStringLiteral("capsule_locked"), QStringLiteral("这封信还没到拆封日。")},
    {QStringLiteral("capsule_not_found"), QStringLiteral("原服务找不到这封信托管的密钥。")},
    {QStringLiteral("invalid_capsule_date"), QStringLiteral("请选择云端日期之后的拆信日期。")},
    {QStringLiteral("capsule_conflict"), QStringLiteral("这封信的托管信息无法确认，正文仍在编辑器中。")},
    {QStringLiteral("archived"), QStringLiteral("交换本已经合上，可以回看之前的记录。")},
    {QStringLiteral("book_not_found"), QStringLiteral("当前账号找不到这个交换本。")},
    {QStringLiteral("rate_limited"), QStringLiteral("操作有点频繁，等一分钟再试。")},
    {QStringLiteral("invalid_input"), QStringLiteral("交换内容不符合长度或格式要求。")}
  };
  return errors.value(reply.error, QStringLiteral("这次操作未完成，请稍后重试。"));
}
