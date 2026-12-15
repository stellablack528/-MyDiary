#pragma once

#include "../network/ApiClient.h"
#include "../network/ExchangeSocket.h"
#include "../network/SyncWorker.h"
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QShowEvent;
class QVBoxLayout;

class ExchangePage final : public QWidget {
  Q_OBJECT
public:
  explicit ExchangePage(QWidget* parent = nullptr);
  bool backToShelf();
  bool hasUnread() const { return m_hasUnread; }

signals:
  void unreadChanged();

protected:
  void showEvent(QShowEvent* event) override;

private:
  struct Draft {
    QString entry;
    QString note;
    int color = 0;
  };

  using ResultHandler = std::function<void(const QJsonObject&)>;
  void resetContext();
  void refresh();
  void loadBooks();
  void showBooks(const QJsonArray& books);
  void onExchangeEvent(const QJsonObject& event);
  void updateUnread();
  void markRead();
  QString accountKey() const;
  void checkMatch();
  void pollMessages();
  void applyMatch(const QJsonObject& data, bool open);
  void selectBook(const QString& id);
  void applyBook(const QJsonObject& book);
  QWidget* messageCard(const QJsonObject& message, const QString& delivery = {});
  void renderOutbox();
  void updateControls();
  void chooseProfile(int profile);
  void setFeedback(const QString& text);
  void action(const QByteArray& method, const QString& suffix, const QJsonObject& data,
              ResultHandler onSuccess);
  void send(bool note);

  ApiClient& m_api;
  ExchangeSocket m_socket;
  SyncWorker m_sync;
  QElapsedTimer m_typingInterval;
  QTimer m_typingExpiry;
  QButtonGroup* m_profiles = nullptr;
  QPushButton* m_activate = nullptr;
  QLabel* m_connection = nullptr;
  QLabel* m_feedback = nullptr;
  QLabel* m_shelfHint = nullptr;
  QListWidget* m_books = nullptr;
  QStackedWidget* m_compactWorkspace = nullptr;
  QPushButton* m_create = nullptr;
  QLineEdit* m_code = nullptr;
  QPushButton* m_join = nullptr;
  QComboBox* m_mood = nullptr;
  QPushButton* m_match = nullptr;
  QLabel* m_bookTitle = nullptr;
  QLabel* m_bookStatus = nullptr;
  QLabel* m_typingHint = nullptr;
  QPushButton* m_invite = nullptr;
  QPushButton* m_archive = nullptr;
  QScrollArea* m_letters = nullptr;
  QVBoxLayout* m_feed = nullptr;
  QVBoxLayout* m_history = nullptr;
  QVBoxLayout* m_outboxFeed = nullptr;
  QLabel* m_empty = nullptr;
  QPlainTextEdit* m_entry = nullptr;
  QPushButton* m_sendEntry = nullptr;
  QLineEdit* m_note = nullptr;
  QComboBox* m_color = nullptr;
  QPushButton* m_sendNote = nullptr;

  QJsonArray m_bookList;
  QJsonObject m_book;
  QString m_bookId;
  QString m_matchState;
  QString m_matchBook;
  int m_matchVersion = 0;
  qint64 m_cursor = 0;
  qint64 m_lastIncomingInFeed = 0;
  int m_context = 0;
  int m_feedVersion = 0;
  bool m_loadingBooks = false;
  bool m_loadingFeed = false;
  bool m_loadingMatch = false;
  bool m_feedDirty = false;
  bool m_booksDirty = false;
  bool m_pendingTurn = false;
  bool m_hasUnread = false;
  QHash<QString, qint64> m_latestEntry;
  QHash<QString, qint64> m_readEntry;
  QSet<qint64> m_displayedOwnMessages;
  bool m_actionBusy = false;
  bool m_linkOk = false;
  QHash<QString, Draft> m_drafts;
  QHash<QString, QString> m_createOperations;
  QString m_draftKey;
  Draft m_draft;
};
