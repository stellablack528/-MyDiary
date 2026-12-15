#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

class ApiClient;
class QWebSocket;

class ExchangeSocket final : public QObject {
  Q_OBJECT
public:
  explicit ExchangeSocket(ApiClient& api, QObject* parent = nullptr);
  bool connected() const;
  void typing(const QString& bookId);

signals:
  void availabilityChanged(bool connected);
  void eventReceived(const QJsonObject& event);

private:
  void restart();
  void open();
  void drop();
  void heartbeat();

  ApiClient& m_api;
  QWebSocket* m_socket = nullptr;
  QTimer m_reconnect;
  QTimer m_heartbeat;
  QElapsedTimer m_lastPong;
  QString m_ping;
  int m_failures = 0;
  bool m_connected = false;
};
