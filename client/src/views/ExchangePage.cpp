#include "ExchangePage.h"
#include "../Theme.h"
#include "../platform/FormFactor.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

namespace {
const QString basePath = QStringLiteral("/api/v1/exchange");

QLabel* label(const QString& text, const char* name = nullptr) {
  auto* result = new QLabel(text);
  result->setTextFormat(Qt::PlainText);
  if (name) result->setObjectName(QString::fromLatin1(name));
  return result;
}

QPushButton* button(const QString& text, const char* name = nullptr, bool primary = false) {
  auto* result = new QPushButton(text);
  if (name) result->setObjectName(QString::fromLatin1(name));
  if (primary) result->setProperty("role", "primary");
  return result;
}

QString moodName(const QString& mood) {
  static const QHash<QString, QString> names{
    {QStringLiteral("happy"), QStringLiteral("开心")},
    {QStringLiteral("calm"), QStringLiteral("平静")},
    {QStringLiteral("hopeful"), QStringLiteral("期待")},
    {QStringLiteral("tired"), QStringLiteral("疲惫")},
    {QStringLiteral("sad"), QStringLiteral("低落")},
    {QStringLiteral("ordinary"), QStringLiteral("平常")}
  };
  return names.value(mood);
}

QString bookName(const QJsonObject& book) {
  if (book.value(QStringLiteral("mode")).toString() == QStringLiteral("anonymous")) {
    return QStringLiteral("匿名交换本 · ") + moodName(book.value(QStringLiteral("mood")).toString());
  }
  return QStringLiteral("好友交换本");
}
} // namespace

ExchangePage::ExchangePage(QWidget* parent)
  : QWidget(parent), m_api(ApiClient::instance()) {
  const bool compact = FormFactor::compact();
  setObjectName(QStringLiteral("exchangePage"));
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(9);

  auto* accountBar = new QHBoxLayout;
  accountBar->setSpacing(6);
  auto* settings = button(QStringLiteral("连接设置"), "exchangeSettings");
  settings->setCheckable(true);
  auto* connectionSettings = new QWidget;
  auto* connectionRow = new QHBoxLayout(connectionSettings);
  connectionRow->setContentsMargins(0, 0, 0, 0);
  connectionRow->setSpacing(5);
  m_profiles = new QButtonGroup(this);
  for (int i = 0; i < 2; ++i) {
    auto* account = button(i == 0 ? QStringLiteral("测试账号 A") : QStringLiteral("测试账号 B"));
    account->setCheckable(true);
    account->setProperty("role", "secondary");
    account->setObjectName(i == 0 ? QStringLiteral("exchangeProfileA") : QStringLiteral("exchangeProfileB"));
    m_profiles->addButton(account, i);
    connectionRow->addWidget(account);
  }
  connect(m_profiles, &QButtonGroup::idClicked, this, &ExchangePage::chooseProfile);
  m_activate = button(QStringLiteral("以访客开始"), "exchangeActivate", true);
  connect(m_activate, &QPushButton::clicked, this, [this] { chooseProfile(m_api.profile()); });
  accountBar->addWidget(m_activate);
  m_connection = label({}, "exchangeMeta");
  accountBar->addWidget(m_connection);
  accountBar->addStretch();
  accountBar->addWidget(settings);
  auto* server = button(QStringLiteral("服务器"), "exchangeServer");
  connectionRow->addWidget(server);
  connectionRow->addStretch();
  connect(settings, &QPushButton::toggled, connectionSettings, &QWidget::setVisible);
  connect(server, &QPushButton::clicked, this, [this] {
    bool accepted = false;
    const auto address = QInputDialog::getText(this, QStringLiteral("交换服务器"), QStringLiteral("服务器地址"),
      QLineEdit::Normal, m_api.server().toString(), &accepted);
    if (accepted && !m_api.setServer(address)) {
      setFeedback(ApiClient::messageFor({0, {}, QStringLiteral("invalid_server")}));
    }
  });
  layout->addLayout(accountBar);
  layout->addWidget(connectionSettings);
  connectionSettings->hide();

  auto* workspace = new QHBoxLayout;
  workspace->setSpacing(11);
  auto* shelf = new QFrame;
  shelf->setObjectName(QStringLiteral("exchangeShelf"));
  if (!compact) shelf->setFixedWidth(171);
  auto* shelfLayout = new QVBoxLayout(shelf);
  shelfLayout->setContentsMargins(10, 10, 10, 10);
  shelfLayout->setSpacing(5);
  shelfLayout->addWidget(label(QStringLiteral("交换本"), "exchangeShelfTitle"));
  m_shelfHint = label({}, "exchangeEmpty");
  m_shelfHint->setWordWrap(true);
  shelfLayout->addWidget(m_shelfHint);

  m_books = new QListWidget;
  m_books->setObjectName(QStringLiteral("exchangeBooks"));
  m_books->setAccessibleName(QStringLiteral("交换本列表"));
  m_books->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_books->setTextElideMode(Qt::ElideRight);
  if (compact) {
    connect(m_books, &QListWidget::itemClicked, this, [this](const QListWidgetItem* item) {
      selectBook(item->data(Qt::UserRole).toString());
    });
    QScroller::grabGesture(m_books->viewport(), QScroller::TouchGesture);
  } else {
    shelfLayout->addWidget(m_books, 1);
    connect(m_books, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem* item) {
      if (item) selectBook(item->data(Qt::UserRole).toString());
    });
  }

  m_create = button(QStringLiteral("创建好友本"), "exchangeCreate", true);
  shelfLayout->addWidget(m_create);
  connect(m_create, &QPushButton::clicked, this, [this] {
    const auto guest = m_api.guestId();
    auto& operation = m_createOperations[guest];
    if (operation.isEmpty()) operation = QUuid::createUuid().toString(QUuid::Id128);
    action("POST", QStringLiteral("/create"), {{QStringLiteral("operationId"), operation}},
      [this, guest](const QJsonObject& book) {
      m_createOperations.remove(guest);
      selectBook(book.value(QStringLiteral("id")).toString());
      applyBook(book);
      setFeedback(QStringLiteral("好友本已创建，可以复制邀请码。"));
    });
  });
  auto* joinRow = new QHBoxLayout;
  joinRow->setSpacing(4);
  m_code = new QLineEdit;
  m_code->setObjectName(QStringLiteral("exchangeCode"));
  m_code->setPlaceholderText(QStringLiteral("6 位邀请码"));
  m_code->setAccessibleName(QStringLiteral("好友邀请码"));
  m_code->setMinimumWidth(0);
  m_code->setMaxLength(6);
  if (compact) m_code->setInputMethodHints(Qt::ImhDigitsOnly);
  m_code->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]{0,6}")), m_code));
  m_join = button(QStringLiteral("加入"), "exchangeJoin");
  joinRow->addWidget(m_code, 1);
  joinRow->addWidget(m_join);
  shelfLayout->addLayout(joinRow);
  connect(m_code, &QLineEdit::textChanged, this, &ExchangePage::updateControls);
  connect(m_code, &QLineEdit::returnPressed, m_join, &QPushButton::click);
  connect(m_join, &QPushButton::clicked, this, [this] {
    action("POST", QStringLiteral("/join"), {{QStringLiteral("code"), m_code->text()}},
      [this](const QJsonObject& book) {
        m_code->clear();
        selectBook(book.value(QStringLiteral("id")).toString());
        applyBook(book);
        setFeedback(QStringLiteral("已加入好友交换本。"));
      });
  });

  shelfLayout->addSpacing(5);
  m_mood = new QComboBox;
  m_mood->setAccessibleName(QStringLiteral("匿名匹配心情"));
  m_mood->setObjectName(QStringLiteral("exchangeMood"));
  for (const char* mood : {"ordinary", "happy", "calm", "hopeful", "tired", "sad"}) {
    const auto key = QString::fromLatin1(mood);
    m_mood->addItem(moodName(key), key);
  }
  shelfLayout->addWidget(m_mood);
  m_match = button(QStringLiteral("按心情匿名匹配"), "exchangeMatch");
  shelfLayout->addWidget(m_match);
  connect(m_match, &QPushButton::clicked, this, [this] {
    if (m_matchState == QStringLiteral("matched")) {
      selectBook(m_matchBook);
      return;
    }
    ++m_matchVersion;
    m_loadingMatch = false;
    if (m_matchState == QStringLiteral("queued")) {
      action("DELETE", QStringLiteral("/match"), {}, [this](const QJsonObject& result) {
        applyMatch(result, true);
        if (m_matchState == QStringLiteral("idle")) setFeedback(QStringLiteral("已退出匹配队列。"));
      });
    } else {
      action("POST", QStringLiteral("/match"), {{QStringLiteral("mood"), m_mood->currentData().toString()}},
        [this](const QJsonObject& result) { applyMatch(result, true); });
    }
  });
  if (compact) {
    shelfLayout->addSpacing(7);
    shelfLayout->addWidget(m_books, 1);
  }
  auto* readingPage = new QWidget;
  auto* reading = new QVBoxLayout(readingPage);
  reading->setContentsMargins(0, 0, 0, 0);
  reading->setSpacing(5);
  auto* header = new QHBoxLayout;
  if (compact) {
    auto* back = button(QStringLiteral("返回"), "exchangeBack");
    connect(back, &QPushButton::clicked, this, &ExchangePage::backToShelf);
    header->addWidget(back);
  }
  auto* headings = new QVBoxLayout;
  headings->setSpacing(1);
  m_bookTitle = label(QStringLiteral("交换信纸"), "exchangeBookTitle");
  if (compact) m_bookTitle->setWordWrap(true);
  m_bookStatus = label({}, "exchangeMeta");
  m_bookStatus->setWordWrap(true);
  headings->addWidget(m_bookTitle);
  headings->addWidget(m_bookStatus);
  header->addLayout(headings, 1);
  m_invite = button(QStringLiteral("复制邀请码"), "exchangeInvite");
  m_archive = button(QStringLiteral("合上本子"), "exchangeArchive");
  header->addWidget(m_invite);
  header->addWidget(m_archive);
  reading->addLayout(header);
  connect(m_invite, &QPushButton::clicked, this, [this] {
    QApplication::clipboard()->setText(m_book.value(QStringLiteral("invite")).toString());
    setFeedback(QStringLiteral("邀请码已复制。"));
  });
  connect(m_archive, &QPushButton::clicked, this, [this] {
    if (QMessageBox::question(this, QStringLiteral("合上交换本"),
          QStringLiteral("合上后，双方都可以回看内容。交换本将停止收信。"),
          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    const auto id = m_bookId;
    action("POST", QStringLiteral("/") + id + QStringLiteral("/archive"), {},
      [this, id](const QJsonObject& book) {
        if (m_bookId == id) applyBook(book);
        setFeedback(QStringLiteral("交换本已合上。"));
      });
  });

  m_letters = new QScrollArea;
  m_letters->setObjectName(QStringLiteral("exchangeLetters"));
  m_letters->setAccessibleName(QStringLiteral("双人交换记录"));
  m_letters->setWidgetResizable(true);
  m_letters->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  auto* letterSheet = new QWidget;
  letterSheet->setObjectName(QStringLiteral("exchangeLetterSheet"));
  m_feed = new QVBoxLayout(letterSheet);
  m_feed->setContentsMargins(10, 10, 10, 10);
  m_feed->setSpacing(8);
  m_feed->setAlignment(Qt::AlignTop);
  m_empty = label({}, "exchangeEmpty");
  m_empty->setAlignment(Qt::AlignCenter);
  m_empty->setWordWrap(true);
  m_feed->addWidget(m_empty);
  m_letters->setWidget(letterSheet);
  if (compact) QScroller::grabGesture(m_letters->viewport(), QScroller::TouchGesture);
  reading->addWidget(m_letters, 1);

  auto* entryRow = new QHBoxLayout;
  entryRow->setSpacing(5);
  m_entry = new QPlainTextEdit;
  m_entry->setObjectName(QStringLiteral("exchangeEntry"));
  m_entry->setAccessibleName(QStringLiteral("交换日记正文"));
  m_entry->setPlaceholderText(QStringLiteral("写给对方的日记"));
  m_entry->setFixedHeight(57);
  m_sendEntry = button(QStringLiteral("投递日记"), "exchangeSendEntry", true);
  entryRow->addWidget(m_entry, 1);
  entryRow->addWidget(m_sendEntry, 0, Qt::AlignBottom);
  reading->addLayout(entryRow);
  connect(m_entry, &QPlainTextEdit::textChanged, this, &ExchangePage::updateControls);
  connect(m_sendEntry, &QPushButton::clicked, this, [this] { send(false); });

  auto* noteRow = new QHBoxLayout;
  noteRow->setSpacing(5);
  m_note = new QLineEdit;
  m_note->setObjectName(QStringLiteral("exchangeNote"));
  m_note->setAccessibleName(QStringLiteral("便利贴内容"));
  m_note->setPlaceholderText(QStringLiteral("写一张便利贴"));
  m_note->setMaxLength(160);
  m_color = new QComboBox;
  m_color->setObjectName(QStringLiteral("exchangeNoteColor"));
  m_color->setAccessibleName(QStringLiteral("便利贴颜色"));
  const auto addColor = [this](const QString& name, const QString& key, const QColor& color) {
    m_color->addItem(Theme::icon(Theme::Icon::Dot, color, 14), name, key);
  };
  addColor(QStringLiteral("蜜桃"), QStringLiteral("peach"), QColor("#d68b71"));
  addColor(QStringLiteral("鼠尾草"), QStringLiteral("sage"), QColor("#80976e"));
  addColor(QStringLiteral("奶油"), QStringLiteral("cream"), QColor("#cda858"));
  addColor(QStringLiteral("丁香"), QStringLiteral("lilac"), QColor("#aa8abf"));
  m_sendNote = button(QStringLiteral("贴上"), "exchangeSendNote");
  noteRow->addWidget(m_note, 1);
  noteRow->addWidget(m_color);
  noteRow->addWidget(m_sendNote);
  reading->addLayout(noteRow);
  connect(m_note, &QLineEdit::textChanged, this, &ExchangePage::updateControls);
  connect(m_note, &QLineEdit::returnPressed, m_sendNote, &QPushButton::click);
  connect(m_sendNote, &QPushButton::clicked, this, [this] { send(true); });
  if (compact) {
    m_compactWorkspace = new QStackedWidget;
    m_compactWorkspace->addWidget(shelf);
    m_compactWorkspace->addWidget(readingPage);
    layout->addWidget(m_compactWorkspace, 1);
    delete workspace;
  } else {
    workspace->addWidget(shelf);
    workspace->addWidget(readingPage, 1);
    layout->addLayout(workspace, 1);
  }

  m_feedback = label({}, "exchangeFeedback");
  m_feedback->setWordWrap(true);
  layout->addWidget(m_feedback);
  connect(&m_api, &ApiClient::contextChanged, this, &ExchangePage::resetContext);
  auto* timer = new QTimer(this);
  timer->setInterval(3200);
  connect(timer, &QTimer::timeout, this, &ExchangePage::refresh);
  timer->start();
  resetContext();
}

void ExchangePage::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  refresh();
}

bool ExchangePage::backToShelf() {
  if (!m_compactWorkspace || m_compactWorkspace->currentIndex() == 0) return false;
  selectBook({});
  return true;
}

void ExchangePage::resetContext() {
  ++m_context;
  m_actionBusy = m_loadingBooks = m_loadingFeed = m_loadingMatch = m_linkOk = false;
  m_profiles->button(m_api.profile())->setChecked(true);
  m_bookList = {};
  m_matchState.clear();
  m_matchBook.clear();
  m_books->clear();
  m_code->clear();
  selectBook({});
  setFeedback({});
  updateControls();
  refresh();
}

void ExchangePage::chooseProfile(int profile) {
  m_api.selectProfile(profile);
  if (m_api.signedIn()) {
    refresh();
    return;
  }
  m_actionBusy = true;
  updateControls();
  const int context = m_context;
  m_api.ensureGuest(this, [this, context](const ApiClient::Reply& reply) {
    if (context != m_context) return;
    m_actionBusy = false;
    setFeedback(!reply.ok() ? ApiClient::messageFor(reply)
      : reply.data.value(QStringLiteral("saved")).toBool(true) ? QStringLiteral("访客身份已启用。")
      : QStringLiteral("访客已启用，本机未能保存这次身份。"));
    updateControls();
    refresh();
  });
}

void ExchangePage::refresh() {
  if (!isVisible() || !m_api.signedIn()) return;
  loadBooks();
  checkMatch();
  pollMessages();
}

void ExchangePage::loadBooks() {
  if (m_loadingBooks) return;
  m_loadingBooks = true;
  const int context = m_context;
  const auto requestId = m_bookId;
  m_api.request("GET", basePath + QStringLiteral("/books"), {}, this,
    [this, context, requestId](const ApiClient::Reply& reply) {
      if (context != m_context) return;
      m_loadingBooks = false;
      m_linkOk = reply.ok();
      if (!reply.ok()) {
        setFeedback(ApiClient::messageFor(reply));
        updateControls();
        return;
      }

      auto books = reply.data.value(QStringLiteral("books")).toArray();
      if (books != m_bookList) {
        m_bookList = books;
        QSignalBlocker block(m_books);
        m_books->clear();
        for (const auto& value : books) {
          const auto book = value.toObject();
          const auto id = book.value(QStringLiteral("id")).toString();
          const auto title = bookName(book);
          const bool archived = book.value(QStringLiteral("state")).toString() == QStringLiteral("archived");
          const auto name = archived ? QStringLiteral("已合上")
            : book.value(QStringLiteral("mode")).toString() == QStringLiteral("anonymous")
              ? QStringLiteral("匿名本") : QStringLiteral("好友本");
          auto* item = new QListWidgetItem(name + QStringLiteral(" · ") + id.right(6), m_books);
          item->setData(Qt::UserRole, id);
          item->setToolTip(title + (archived ? QStringLiteral(" · 已合上") : QString()));
          if (m_bookId == id) m_books->setCurrentItem(item);
        }
      }
      if (!m_compactWorkspace && m_bookId.isEmpty() && m_books->count()) {
        m_books->setCurrentRow(0);
      }
      // A newer send/join can update the open book while a list request is in flight.
      // The message feed supplies the live state for the book being read.
      if (requestId == m_bookId && m_book.isEmpty()) {
        for (const auto& value : books) {
          const auto book = value.toObject();
          if (book.value(QStringLiteral("id")).toString() == m_bookId) applyBook(book);
        }
      }
      updateControls();
    });
}

void ExchangePage::checkMatch() {
  if (m_loadingMatch || m_actionBusy) return;
  m_loadingMatch = true;
  const auto context = m_context;
  const auto matchVersion = m_matchVersion;
  m_api.request("GET", basePath + QStringLiteral("/match"), {}, this,
    [this, context, matchVersion](const ApiClient::Reply& reply) {
      if (context != m_context || matchVersion != m_matchVersion) return;
      m_loadingMatch = false;
      if (reply.ok() && !m_actionBusy) applyMatch(reply.data, m_matchState == QStringLiteral("queued"));
    });
}

void ExchangePage::applyMatch(const QJsonObject& data, bool open) {
  const auto state = data.value(QStringLiteral("state")).toString();
  if (state == QStringLiteral("queued") && m_matchState != state) {
    setFeedback(QStringLiteral("正在等待相同心情的来信。"));
  }
  if (state == QStringLiteral("idle") && m_matchState == QStringLiteral("queued")) {
    setFeedback(QStringLiteral("已离开匹配队列。"));
  }
  m_matchState = state;
  m_matchBook = data.value(QStringLiteral("bookId")).toString();
  if (state == QStringLiteral("matched") && open) {
    selectBook(m_matchBook);
    setFeedback(QStringLiteral("匹配成功，可以开始交换日记。"));
  }
  updateControls();
}

void ExchangePage::selectBook(const QString& id) {
  if (m_compactWorkspace) {
    m_compactWorkspace->setCurrentIndex(id.isEmpty() ? 0 : 1);
  }
  if (m_bookId == id) return;
  if (!m_draftKey.isEmpty()) {
    m_draft.entry = m_entry->toPlainText();
    m_draft.note = m_note->text();
    m_draft.color = m_color->currentIndex();
    if (m_draft.entry.isEmpty() && m_draft.note.isEmpty()) m_drafts.remove(m_draftKey);
    else m_drafts.insert(m_draftKey, m_draft);
  }
  m_bookId = id;
  m_draftKey = id.isEmpty() ? QString() : m_api.guestId() + u'/' + id;
  m_draft = m_drafts.value(m_draftKey);
  m_entry->setPlainText(m_draft.entry);
  m_note->setText(m_draft.note);
  m_color->setCurrentIndex(m_draft.color);
  m_cursor = 0;
  m_loadingFeed = false;
  ++m_feedVersion;
  m_book = {};
  while (m_feed->count() > 1) {
    auto* item = m_feed->takeAt(1);
    delete item->widget();
    delete item;
  }
  m_empty->show();
  for (int i = 0; i < m_books->count(); ++i) {
    auto* item = m_books->item(i);
    if (item->data(Qt::UserRole).toString() == id) {
      const QSignalBlocker block(m_books);
      m_books->setCurrentItem(item);
      break;
    }
  }
  updateControls();
  pollMessages();
}

void ExchangePage::applyBook(const QJsonObject& book) {
  if (book.value(QStringLiteral("id")).toString() != m_bookId) return;
  m_book = book;
  updateControls();
}

void ExchangePage::pollMessages() {
  if (m_loadingFeed || m_bookId.isEmpty() || !m_api.signedIn() || !isVisible()) return;
  m_loadingFeed = true;
  const int version = m_feedVersion;
  const auto path = basePath + QStringLiteral("/%1/messages?after=%2").arg(m_bookId).arg(m_cursor);
  m_api.request("GET", path, {}, this, [this, version](const ApiClient::Reply& reply) {
    if (version != m_feedVersion) return;
    m_loadingFeed = false;
    if (!reply.ok()) {
      setFeedback(ApiClient::messageFor(reply));
      return;
    }
    const auto entries = reply.data.value(QStringLiteral("messages")).toArray();
    auto* bar = m_letters->verticalScrollBar();
    const bool atEnd = bar->maximum() - bar->value() < 24;
    for (const auto& entry : entries) addMessage(entry.toObject());
    m_cursor = reply.data.value(QStringLiteral("cursor")).toInteger(m_cursor);
    applyBook(reply.data.value(QStringLiteral("book")).toObject());
    if (atEnd && !entries.isEmpty()) {
      QTimer::singleShot(0, this, [bar] { bar->setValue(bar->maximum()); });
    }
    if (reply.data.value(QStringLiteral("hasMore")).toBool()) {
      QTimer::singleShot(0, this, &ExchangePage::pollMessages);
    }
  });
}

void ExchangePage::addMessage(const QJsonObject& message) {
  m_empty->hide();
  const bool mine = message.value(QStringLiteral("mine")).toBool();
  const bool note = message.value(QStringLiteral("kind")).toString() == QStringLiteral("note");
  auto* line = new QWidget;
  auto* row = new QHBoxLayout(line);
  row->setContentsMargins(0, 0, 0, 0);
  auto* letter = new QFrame;
  letter->setObjectName(note ? QStringLiteral("exchangeSticky") : QStringLiteral("exchangeLetter"));
  letter->setProperty("mine", mine);
  letter->setProperty("noteColor", message.value(QStringLiteral("color")).toString());
  letter->setMaximumWidth(510);
  auto* content = new QVBoxLayout(letter);
  content->setContentsMargins(10, 6, 10, 8);
  content->setSpacing(4);
  const auto timestamp = QDateTime::fromSecsSinceEpoch(
    message.value(QStringLiteral("createdAt")).toInteger()).toString(QStringLiteral("MM-dd HH:mm"));
  auto* from = label((mine ? QStringLiteral("我") : QStringLiteral("对方")) +
    (note ? QStringLiteral(" · 便利贴 · ") : QStringLiteral(" · ")) + timestamp, "exchangeMeta");
  auto* text = label(message.value(QStringLiteral("body")).toString(), "exchangeLetterBody");
  text->setTextInteractionFlags(Qt::TextSelectableByMouse);
  text->setWordWrap(true);
  content->addWidget(from);
  content->addWidget(text);
  if (mine) row->addStretch(1);
  row->addWidget(letter, 4);
  if (!mine) row->addStretch(1);
  m_feed->addWidget(line);
}

void ExchangePage::updateControls() {
  const bool signedIn = m_api.signedIn();
  const bool available = signedIn && !m_actionBusy;
  const auto state = m_book.value(QStringLiteral("state")).toString();
  const auto invite = m_book.value(QStringLiteral("invite")).toString();
  const bool active = state == QStringLiteral("active");
  const bool myTurn = m_book.value(QStringLiteral("myTurn")).toBool();
  const bool queued = m_matchState == QStringLiteral("queued");
  const bool matched = m_matchState == QStringLiteral("matched");
  m_connection->setText(!signedIn ? QString() : m_linkOk ? QStringLiteral("已连接") : QStringLiteral("待连接"));
  m_connection->setVisible(signedIn);
  m_activate->setVisible(!signedIn);
  m_activate->setEnabled(!m_actionBusy);
  for (auto* profile : m_profiles->buttons()) profile->setEnabled(!m_actionBusy);
  m_shelfHint->setText(!signedIn ? QStringLiteral("用访客身份与好友交换日记，也可以按心情匿名匹配。")
    : QStringLiteral("有好友的邀请码？输入后即可加入。"));
  m_shelfHint->setVisible(m_books->count() == 0);
  m_create->setEnabled(available);
  m_code->setEnabled(available);
  m_join->setEnabled(available && m_code->text().size() == 6);
  m_mood->setEnabled(available && !queued && !matched);
  m_match->setEnabled(available);
  m_match->setText(queued ? QStringLiteral("取消匹配") : matched
    ? QStringLiteral("打开匿名交换本") : QStringLiteral("按心情匿名匹配"));
  m_bookTitle->setText(m_book.isEmpty() ? QStringLiteral("交换信纸") : bookName(m_book));
  QString detail;
  if (state == QStringLiteral("waiting")) {
    if (!invite.isEmpty()) detail = QStringLiteral("邀请码  %1").arg(invite);
    else if (m_book.value(QStringLiteral("inviteExpired")).toBool()) detail = QStringLiteral("邀请码已过期");
    else detail = QStringLiteral("等待好友加入");
  } else if (active) {
    detail = myTurn ? QStringLiteral("轮到你投递日记") : QStringLiteral("等对方投递日记");
  } else if (state == QStringLiteral("archived")) {
    detail = QStringLiteral("已合上 · 可回看");
  } else if (!m_bookId.isEmpty()) {
    detail = QStringLiteral("正在打开");
  }
  m_bookStatus->setText(detail);
  m_bookStatus->setVisible(!detail.isEmpty());
  m_invite->setVisible(!invite.isEmpty());
  m_archive->setVisible(active || state == QStringLiteral("waiting"));
  m_archive->setEnabled(available);
  m_empty->setText(!signedIn ? QStringLiteral("启用访客后，就可以开始交换日记。")
    : m_bookId.isEmpty() ? QStringLiteral("创建、加入或选择一本交换本。")
    : active ? QStringLiteral("这里会收到你们交换的日记。") : QStringLiteral("这本交换本还没有来信。"));
  m_entry->setReadOnly(!available || !myTurn);
  m_note->setReadOnly(!available || !active);
  m_color->setEnabled(available && active);
  m_sendEntry->setEnabled(available && myTurn && !m_entry->toPlainText().trimmed().isEmpty());
  m_sendNote->setEnabled(available && active && !m_note->text().trimmed().isEmpty());
}

void ExchangePage::setFeedback(const QString& text) {
  m_feedback->setText(text);
  m_feedback->setVisible(!text.isEmpty());
}

void ExchangePage::action(const QByteArray& method, const QString& suffix, const QJsonObject& data,
                          ResultHandler onSuccess) {
  if (m_actionBusy || !m_api.signedIn()) return;
  m_actionBusy = true;
  setFeedback({});
  updateControls();
  const int context = m_context;
  m_api.request(method, basePath + suffix, data, this,
    [this, context, onSuccess = std::move(onSuccess)](const ApiClient::Reply& reply) {
      if (context != m_context) return;
      m_actionBusy = false;
      if (reply.ok()) onSuccess(reply.data);
      else setFeedback(ApiClient::messageFor(reply));
      updateControls();
      refresh();
    });
}

void ExchangePage::send(bool note) {
  if (m_actionBusy || m_bookId.isEmpty()) return;
  const auto body = (note ? m_note->text() : m_entry->toPlainText()).trimmed();
  if (body.isEmpty()) return;
  if (body.toUtf8().size() > (note ? 480 : 20000)) {
    setFeedback(note ? QStringLiteral("便利贴文字太长了。") : QStringLiteral("这篇交换日记太长了。"));
    return;
  }
  QJsonObject data{{QStringLiteral("body"), body}};
  if (note) {
    data.insert(QStringLiteral("bookId"), m_bookId);
    data.insert(QStringLiteral("color"), QJsonValue::fromVariant(m_color->currentData()));
  }
  auto& previous = note ? m_draft.pendingNote : m_draft.pendingEntry;
  auto lastData = previous;
  const auto operation = lastData.take(QStringLiteral("operationId"));
  data.insert(QStringLiteral("operationId"), lastData == data && operation.isString() ? operation
    : QJsonValue(QUuid::createUuid().toString(QUuid::Id128)));
  previous = data;
  const int version = m_feedVersion;
  action("POST", note ? QStringLiteral("/notes") : QStringLiteral("/") + m_bookId + QStringLiteral("/entries"),
    data, [this, note, version](const QJsonObject&) {
      if (m_feedVersion != version) return;
      if (note) {
        m_draft.pendingNote = {};
        m_note->clear();
      } else {
        m_draft.pendingEntry = {};
        m_entry->clear();
        m_book.insert(QStringLiteral("myTurn"), false);
      }
      ++m_feedVersion;
      m_loadingFeed = false;
      setFeedback(note ? QStringLiteral("已贴上便利贴。") : QStringLiteral("日记已投递。"));
      auto* bar = m_letters->verticalScrollBar();
      bar->setValue(bar->maximum());
    });
}
