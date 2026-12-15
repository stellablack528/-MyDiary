#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVector>

class ApiClient;

class SyncWorker final : public QObject {
  Q_OBJECT
public:
  struct Item {
    QString id;
    QString book;
    bool note = false;
    QJsonObject data;
    qint64 createdAt = 0;
    int revision = 1;
    QString state;
    QString error;
    qint64 serverId = 0;
    qint64 nextAttempt = 0;
  };

  explicit SyncWorker(ApiClient& api, QObject* parent = nullptr);
  bool enqueue(const QString& book, bool note, QJsonObject data);
  QVector<Item> items(const QString& book) const;
  void observe(const QString& book, const QString& operation, qint64 serverId);
  bool discardRejected(const QString& operation);
  void networkRestored();

signals:
  void changed(const QString& book);
  void delivered(const QString& book, bool note);
  void storageError();

private:
  void pump();
  ApiClient& m_api;
  QTimer m_timer;
  bool m_sending = false;
};
