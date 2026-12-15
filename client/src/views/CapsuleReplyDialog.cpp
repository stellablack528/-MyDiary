#include "CapsuleReplyDialog.h"

#include "JournalPaper.h"
#include "MoodPicker.h"
#include "TimeEchoPoster.h"
#include "../database/Database.h"
#include "../platform/FormFactor.h"

#include <QDateTime>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QStyle>
#include <QTextDocumentFragment>
#include <QTimeZone>
#include <QVBoxLayout>

namespace {
QLabel* plainLabel(const QString& text, QWidget* parent = nullptr) {
  auto* label = new QLabel(text, parent);
  label->setTextFormat(Qt::PlainText);
  return label;
}

QString stamp(const QString& date, const QString& mood) {
  return mood.isEmpty() ? date : date + QStringLiteral("  ·  ") + mood;
}

QString selectedOrFull(const JournalPaper& paper) {
  const auto cursor = paper.textCursor();
  return cursor.hasSelection() ? cursor.selection().toPlainText() : paper.toPlainText();
}
}

CapsuleReplyDialog::CapsuleReplyDialog(const DiaryEntry& original, QWidget* parent)
  : QDialog(parent), m_original(original) {
  setObjectName(QStringLiteral("capsuleReplyDialog"));
  setWindowTitle(QStringLiteral("给过去的自己回信"));
  const bool compact = FormFactor::compact();
  resize(compact && parent ? parent->size() : QSize(980, 680));
#ifdef Q_OS_ANDROID
  setWindowState(Qt::WindowMaximized);
#endif
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(compact ? QMargins(13, 12, 13, 11) : QMargins(24, 20, 24, 18));
  column->setSpacing(12);
  auto* title = plainLabel(windowTitle(), this);
  title->setObjectName(QStringLiteral("dialogTitle"));
  title->setWordWrap(true);
  column->addWidget(title);

  auto* pair = new QBoxLayout(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  pair->setSpacing(12);
  if (compact) {
    auto* panes = new QWidget;
    pair->setContentsMargins(0, 0, 0, 0);
    panes->setLayout(pair);
    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("capsuleReplyScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(panes);
    QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
    column->addWidget(scroll, 1);
  } else {
    column->addLayout(pair, 1);
  }

  auto* originalPanel = new QFrame;
  originalPanel->setProperty("panel", true);
  auto* originalLayout = new QVBoxLayout(originalPanel);
  originalLayout->setContentsMargins(13, 10, 13, 12);
  originalLayout->setSpacing(6);
  auto* originalLabel = plainLabel(QStringLiteral("当时的信"));
  originalLabel->setObjectName(QStringLiteral("sectionTitle"));
  originalLayout->addWidget(originalLabel);
  const auto originalEmoji = MoodPicker::displayEmoji(m_original.moodEmoji, m_original.mood);
  auto* originalStamp = plainLabel(stamp(m_original.date, originalEmoji));
  originalStamp->setProperty("muted", true);
  originalLayout->addWidget(originalStamp);
  if (!m_original.title.isEmpty()) {
    auto* subject = plainLabel(m_original.title);
    subject->setWordWrap(true);
    originalLayout->addWidget(subject);
  }

  m_originalBody = new JournalPaper;
  m_originalBody->setObjectName(QStringLiteral("capsuleReplyOriginal"));
  m_originalBody->setAccessibleName(QStringLiteral("原信正文"));
  m_originalBody->setReadOnly(true);
  m_originalBody->setPaper(m_original.paper);
  m_originalBody->setPlainText(m_original.body);
  m_originalBody->setMinimumHeight(compact ? 108 : 160);
  originalLayout->addWidget(m_originalBody, 1);
  pair->addWidget(originalPanel, 1);

  m_loaded = Database::instance().getCapsuleReply(original.id, m_savedReply);
  auto* replyPanel = new QFrame;
  replyPanel->setProperty("panel", true);
  auto* replyLayout = new QVBoxLayout(replyPanel);
  replyLayout->setContentsMargins(13, 10, 13, 12);
  replyLayout->setSpacing(6);
  auto* replyLabel = plainLabel(QStringLiteral("现在的回信"));
  replyLabel->setObjectName(QStringLiteral("sectionTitle"));
  replyLayout->addWidget(replyLabel);
  m_replyStamp = plainLabel(replyDate());
  m_replyStamp->setProperty("muted", true);
  replyLayout->addWidget(m_replyStamp);

  m_replyBody = new JournalPaper;
  m_replyBody->setObjectName(QStringLiteral("capsuleReplyBody"));
  m_replyBody->setAccessibleName(QStringLiteral("回信正文"));
  m_replyBody->setPlaceholderText(QStringLiteral("现在的你，想对那一天的自己说什么？"));
  m_replyBody->setPaper(QStringLiteral("lined"));
  m_replyBody->setPlainText(m_savedReply.body);
  m_replyBody->setMinimumHeight(compact ? 135 : 160);
  replyLayout->addWidget(m_replyBody, 1);

  m_mood = new MoodPicker(replyPanel, true);
  m_mood->setMood(m_savedReply.moodEmoji, QString());
  replyLayout->addWidget(m_mood);
  pair->addWidget(replyPanel, compact ? 2 : 1);

  m_status = plainLabel(QString());
  m_status->setWordWrap(true);
  m_status->setProperty("muted", true);
  m_status->hide();
  column->addWidget(m_status);

  auto* actions = new QHBoxLayout;
  actions->addStretch();
  auto* back = new QPushButton(QStringLiteral("返回"));
  m_preview = new QPushButton(QStringLiteral("预览长图"));
  m_preview->setObjectName(QStringLiteral("previewEchoPoster"));
  m_save = new QPushButton(QStringLiteral("保存回信"));
  m_save->setObjectName(QStringLiteral("saveCapsuleReply"));
  m_save->setProperty("role", "primary");
  actions->addWidget(back);
  actions->addWidget(m_preview);
  actions->addWidget(m_save);
  column->addLayout(actions);
  for (auto* button : {back, m_preview, m_save}) button->setAutoDefault(false);

  const auto updateActions = [this] {
    const auto body = m_replyBody->toPlainText();
    const bool canSave = m_loaded && !body.trimmed().isEmpty() && body.size() <= 50000;
    m_save->setEnabled(canSave);
    m_preview->setEnabled(!body.trimmed().isEmpty());
    if (body.size() > 50000) showStatus(QStringLiteral("回信最多 50,000 字。"), true);
  };
  connect(m_replyBody, &JournalPaper::textChanged, this, updateActions);
  connect(back, &QPushButton::clicked, this, &CapsuleReplyDialog::reject);
  connect(m_save, &QPushButton::clicked, this, &CapsuleReplyDialog::saveReply);
  connect(m_preview, &QPushButton::clicked, this, &CapsuleReplyDialog::previewPoster);
  if (!m_loaded) showStatus(QStringLiteral("本地回信无法读取。"), true);
  updateActions();
  if (!compact) m_replyBody->setFocus();
}

QString CapsuleReplyDialog::replyDate() const {
  if (!m_savedReply.createdAt.isEmpty()) {
    const auto time = QDateTime::fromString(m_savedReply.createdAt, Qt::ISODate);
    if (time.isValid()) return time.toTimeZone(QTimeZone(8 * 3600)).date().toString(Qt::ISODate);
  }
  return Database::instance().today();
}

void CapsuleReplyDialog::showStatus(const QString& message, bool error) {
  m_status->setText(message);
  m_status->setObjectName(error ? QStringLiteral("formError") : QString());
  m_status->style()->unpolish(m_status);
  m_status->style()->polish(m_status);
  m_status->setVisible(!message.isEmpty());
}

void CapsuleReplyDialog::saveReply() {
  auto reply = m_savedReply;
  reply.body = m_replyBody->toPlainText();
  reply.moodEmoji = m_mood->emoji();
  if (!Database::instance().saveCapsuleReply(m_original.id, reply)) {
    showStatus(Database::instance().lastError(), true);
    return;
  }
  m_savedReply = std::move(reply);
  m_replyStamp->setText(stamp(replyDate(), m_savedReply.moodEmoji));
  showStatus(QStringLiteral("回信已存到本机。"));
}

void CapsuleReplyDialog::reject() {
  const bool modified = m_replyBody->toPlainText() != m_savedReply.body || m_mood->emoji() != m_savedReply.moodEmoji;
  if (modified && QMessageBox::question(this, QStringLiteral("回信尚未保存"),
      QStringLiteral("离开会丢弃这次修改。离开回信页吗？"), QMessageBox::Yes | QMessageBox::Cancel,
      QMessageBox::Cancel) != QMessageBox::Yes) return;
  QDialog::reject();
}

void CapsuleReplyDialog::previewPoster() {
  const EchoPanel original{
    QStringLiteral("当时的信"), m_original.date,
    MoodPicker::displayEmoji(m_original.moodEmoji, m_original.mood),
    m_original.title.isEmpty() ? QStringLiteral("写给未来的自己") : m_original.title,
    selectedOrFull(*m_originalBody)
  };
  const EchoPanel reply{QStringLiteral("现在的回信"), replyDate(), m_mood->emoji(),
                        QStringLiteral("给过去的自己"), selectedOrFull(*m_replyBody)};
  const auto poster = TimeEchoPoster::render(original, reply);
  if (poster.isNull()) {
    showStatus(QStringLiteral("长图无法生成。可在两栏选中想分享的正文片段后重试。"), true);
    return;
  }

  QDialog preview(this);
  preview.setWindowTitle(QStringLiteral("时光回响 · 长图预览"));
  preview.setObjectName(QStringLiteral("timeEchoPreview"));
  const bool compact = FormFactor::compact();
  preview.resize(compact ? size() : QSize(730, 720));
#ifdef Q_OS_ANDROID
  preview.setWindowState(Qt::WindowMaximized);
#endif
  auto* layout = new QVBoxLayout(&preview);
  auto* scroll = new QScrollArea;
  scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
  auto* image = new QLabel;
  image->setAccessibleName(QStringLiteral("时光回响长图"));
  const auto pixelRatio = preview.devicePixelRatioF();
  auto scaled = poster.scaledToWidth(qRound((compact ? qMax(230, width() - 52) : 664) * pixelRatio),
                                    Qt::SmoothTransformation);
  scaled.setDevicePixelRatio(pixelRatio);
  image->setPixmap(QPixmap::fromImage(std::move(scaled)));
  image->adjustSize();
  scroll->setWidget(image);
  if (compact) QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
  layout->addWidget(scroll, 1);
  auto* info = plainLabel(QStringLiteral("PNG 会包含预览里的信件内容。"));
  info->setProperty("muted", true);
  info->setWordWrap(true);
  layout->addWidget(info);
  auto* actions = new QHBoxLayout;
  actions->addStretch();
  auto* close = new QPushButton(QStringLiteral("返回"));
  auto* save = new QPushButton(QStringLiteral("导出 PNG"));
  save->setObjectName(QStringLiteral("saveEchoPoster"));
  save->setProperty("role", "primary");
  actions->addWidget(close);
  actions->addWidget(save);
  layout->addLayout(actions);
  connect(close, &QPushButton::clicked, &preview, &QDialog::reject);
  connect(save, &QPushButton::clicked, &preview, [&preview, &poster, info] {
    const auto path = QFileDialog::getSaveFileName(&preview, QStringLiteral("导出时光回响"),
      QStringLiteral("时光回响.png"), QStringLiteral("PNG 图片 (*.png)"));
    if (path.isEmpty()) return;
    info->setText(TimeEchoPoster::save(poster, path)
      ? QStringLiteral("长图已保存。") : QStringLiteral("无法写入该位置，请换一个保存位置。"));
  });
  preview.exec();
}
