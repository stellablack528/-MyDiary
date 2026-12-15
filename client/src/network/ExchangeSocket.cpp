#include "ExchangeSocket.h"
#include "ApiClient.h"

#include <QJsonDocument>
#include <QRandomGenerator>
#include <QUuid>
#include <QWebSocket>
#include <algorithm>

ExchangeSocket::ExchangeSocket(ApiClient& api, QObject* parent) : QObject(parent), m_api(api) {
  m_reconnect.setSingleShot(true);
  m_heartbeat.setInterval(15000);
  connect(&m_reconnect, &QTimer::timeout, this, &ExchangeSocket::open);
  connect(&m_heartbeat, &QTimer::timeout, this, &ExchangeSocket::heartbeat);
  connect(&api, &ApiClient::contextChanged, this, &ExchangeSocket::restart);
  connect(&api, &ApiClient::credentialsChanged, this, &ExchangeSocket::restart);
  m_reconnect.start(0);
}

bool ExchangeSocket::connected() const { return m_connected; }

void ExchangeSocket::restart() {
  m_reconnect.stop();
  drop();
  m_reconnect.stop();
  m_failures = 0;
  if (m_api.signedIn()) m_reconnect.start(0);
}

void ExchangeSocket::open() {
  if (!m_api.signedIn() || m_socket) return;
  auto* socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
  m_socket = socket;
  socket->setMaxAllowedIncomingMessageSize(4096);
  socket->setMaxAllowedIncomingFrameSize(4096);
  connect(socket, &QWebSocket::connected, this, [this] {
    m_connected = true;
    m_failures = 0;
    m_lastPong.start();
    m_heartbeat.start();
    heartbeat();
    emit availabilityChanged(true);
  });
  const auto failed = [this, socket] { if (m_socket == socket) drop(); };
  connect(socket, &QWebSocket::disconnected, this, failed, Qt::QueuedConnection);
  connect(socket, &QWebSocket::errorOccurred, this, failed, Qt::QueuedConnection);
  connect(socket, &QWebSocket::textMessageReceived, this, [this](const QString& text) {
    const auto data = QJsonDocument::fromJson(text.toUtf8()).object();
    const auto type = data.value("type").toString();
    if (type == "pong" && !m_ping.isEmpty() && data.value("nonce").toString() == m_ping) {
      m_lastPong.restart();
      m_ping.clear();
    } else if ((type == "changed" || type == "typing") && !data.value("bookId").toString().isEmpty()) {
      emit eventReceived(data);
    }
  });
  QTimer::singleShot(10000, socket, [this, socket] {
    if (socket == m_socket && !connected()) drop();
  });
  socket->open(m_api.eventRequest());
}

void ExchangeSocket::drop() {
  if (m_socket) {
    auto* socket = m_socket;
    m_socket = nullptr;
    socket->disconnect(this);
    if (socket->state() == QAbstractSocket::ConnectedState) {
      connect(socket, &QWebSocket::disconnected, socket, &QObject::deleteLater);
      QTimer::singleShot(1000, socket, &QObject::deleteLater);
      socket->close();
    } else {
      socket->abort();
      socket->deleteLater();
    }
  }
  m_heartbeat.stop();
  m_ping.clear();
  if (m_connected) {
    m_connected = false;
    emit availabilityChanged(false);
  }
  if (m_api.signedIn() && !m_reconnect.isActive()) {
    const int delay = std::min(60000, 1000 << std::min(m_failures++, 6));
    m_reconnect.start(delay + QRandomGenerator::global()->bounded(400));
  }
}

void ExchangeSocket::heartbeat() {
  if (m_lastPong.elapsed() >= 30000) {
    drop();
    return;
  }
  if (m_ping.isEmpty()) {
    m_ping = QUuid::createUuid().toString(QUuid::Id128);
    const QJsonObject ping{{"type", "ping"}, {"nonce", m_ping}};
    m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(ping).toJson(QJsonDocument::Compact)));
  }
}

void ExchangeSocket::typing(const QString& bookId) {
  if (!connected()) return;
  const QJsonObject data{{"type", "typing"}, {"bookId", bookId}};
  m_socket->sendTextMessage(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}
