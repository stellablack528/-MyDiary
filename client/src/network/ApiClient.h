#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>
#include <QUrl>
#include <array>
#include <functional>

class ApiClient final : public QObject {
  Q_OBJECT
public:
  struct Reply {
    int status = 0;
    QJsonObject data;
    QString error;
    bool ok() const { return error.isEmpty() && status >= 200 && status < 300; }
  };
  using Handler = std::function<void(const Reply&)>;

  static ApiClient& instance();
  QUrl server() const { return m_server; }
  QNetworkRequest eventRequest() const;
  bool setServer(const QString& address);
  int profile() const { return m_profile; }
  QString guestId() const { return m_guests[m_profile].id; }
  bool signedIn() const { return !m_guests[m_profile].token.isEmpty(); }

  void selectProfile(int profile);
  void ensureGuest(QObject* context, Handler handler);
  void request(const QByteArray& method, const QString& path, const QJsonObject& data,
               QObject* context, Handler handler, bool authenticated = true,
               const QUrl& publicOrigin = {});
  static QString messageFor(const Reply& reply);

signals:
  void contextChanged();
  void credentialsChanged();

private:
  struct Guest { QString id; QByteArray token; };
  explicit ApiClient(QObject* parent);
  static QUrl parseServer(const QString& address);
  QString guestPath(int profile) const;
  void loadGuest(int profile);
  bool saveGuest(int profile);
  QNetworkAccessManager m_network;
  QUrl m_server;
  int m_profile = 0;
  std::array<Guest, 2> m_guests;
};
