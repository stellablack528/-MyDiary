#include "EditorDialog.h"
#include "../database/Database.h"
#include "../network/ApiClient.h"
#include "JournalPaper.h"
#include "MoodPicker.h"
#include "../Theme.h"
#include "../platform/FormFactor.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QTimeZone>
#include <QVBoxLayout>

EditorDialog::EditorDialog(QWidget* parent) : QDialog(parent) {
  setWindowTitle(QStringLiteral("写日记"));
  setModal(true);
  resize(FormFactor::compact() && parent ? parent->size() : QSize(615, 540));
#ifdef Q_OS_ANDROID
  setWindowState(Qt::WindowMaximized);
#endif
  QTimeZone tz("Asia/Shanghai");
  if (!tz.isValid()) tz = QTimeZone::systemTimeZone();
  m_today = QDateTime::currentDateTime().toTimeZone(tz).toString(QStringLiteral("yyyy-MM-dd"));
  buildUi();
}

void EditorDialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  if (FormFactor::compact() || !Theme::motionEnabled()) return;
  setWindowOpacity(0.65);
  auto* fade = new QPropertyAnimation(this, "windowOpacity", this);
  fade->setDuration(160);
  fade->setEndValue(1.0);
  fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void EditorDialog::buildUi() {
  const QDate today = QDate::fromString(m_today, Qt::ISODate);
  const bool compact = FormFactor::compact();
  auto* shell = new QVBoxLayout(this);
  auto* root = shell;
  shell->setContentsMargins(compact ? QMargins(13, 12, 13, 10) : QMargins(24, 21, 24, 20));
  if (compact) {
    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("mobileEditorScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    auto* fields = new QWidget;
    root = new QVBoxLayout(fields);
    root->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(fields);
    QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
    shell->addWidget(scroll, 1);
  }
  root->setSpacing(11);

  m_heading = new QLabel(QStringLiteral("写日记"));
  m_heading->setObjectName(QStringLiteral("dialogTitle"));
  root->addWidget(m_heading);

  // 日期
  auto* dateRow = new QHBoxLayout();
  auto* dateLabel = new QLabel(QStringLiteral("记录日期"));
  dateLabel->setProperty("muted", true);
  dateRow->addWidget(dateLabel);
  dateLabel->setVisible(!compact);
  m_date = new QDateEdit();
  dateLabel->setBuddy(m_date);
  m_date->setCalendarPopup(true);
  m_date->setAccessibleName(QStringLiteral("记录日期"));
  m_date->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
  m_date->setDate(today);
  m_date->setMaximumDate(today);
  dateRow->addWidget(m_date);
  dateRow->addStretch();
  auto* paperLabel = new QLabel(compact ? QStringLiteral("纸张") : QStringLiteral("日记纸张"));
  paperLabel->setProperty("muted", true);
  m_paperChoice = new QComboBox;
  m_paperChoice->setObjectName(QStringLiteral("diaryPaperChoice"));
  m_paperChoice->setAccessibleName(paperLabel->text());
  m_paperChoice->setIconSize(QSize(28, 20));
  paperLabel->setBuddy(m_paperChoice);
  for (const auto& [key, label] : JournalPaper::styles())
    m_paperChoice->addItem(JournalPaper::swatch(key), label, key);
  dateRow->addWidget(paperLabel);
  dateRow->addWidget(m_paperChoice);
  root->addLayout(dateRow);

  auto* paper = new QFrame;
  paper->setObjectName(QStringLiteral("writingPaper"));
  auto* fields = new QVBoxLayout(paper);
  fields->setContentsMargins(9, 6, 9, 9);
  fields->setSpacing(3);
  m_title = new QLineEdit();
  m_title->setObjectName(QStringLiteral("entryTitle"));
  m_title->setAccessibleName(QStringLiteral("日记标题"));
  m_title->setPlaceholderText(QStringLiteral("给这一天起个名字"));
  m_title->setMaxLength(120);
  fields->addWidget(m_title);
  auto* line = new QFrame;
  line->setObjectName(QStringLiteral("formDivider"));
  line->setFixedHeight(1);
  fields->addWidget(line);

  m_body = new JournalPaper;
  m_body->setObjectName(QStringLiteral("entryBody"));
  m_body->setAccessibleName(QStringLiteral("日记正文"));
  m_body->setPlaceholderText(QStringLiteral("今天发生了什么？"));
  m_body->setMinimumHeight(160);
  fields->addWidget(m_body, 1);
  root->addWidget(paper, 1);
  connect(m_paperChoice, &QComboBox::currentIndexChanged, this, [this] {
    m_body->setPaper(m_paperChoice->currentData().toString());
  });

  // 心情
  m_moodPicker = new MoodPicker;
  root->addWidget(m_moodPicker);

  // 时间胶囊
  m_capsule = new QCheckBox(QStringLiteral("封存为时间胶囊"));
  root->addWidget(m_capsule);

  m_capsuleSettings = new QWidget();
  auto* cs = new QHBoxLayout(m_capsuleSettings);
  cs->setContentsMargins(0, 0, 0, 0);
  cs->setSpacing(8);
  cs->addWidget(new QLabel(QStringLiteral("拆信日期")));
  m_unlockDate = new QDateEdit();
  m_unlockDate->setCalendarPopup(true);
  m_unlockDate->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
  m_unlockDate->setAccessibleName(QStringLiteral("拆信日期"));
  m_unlockDate->setDate(today.addDays(1));
  m_unlockDate->setMinimumDate(today.addDays(1));
  cs->addWidget(m_unlockDate);
  auto* s3 = new QPushButton(QStringLiteral("3 个月后"));
  auto* s12 = new QPushButton(QStringLiteral("1 年后"));
  s3->setProperty("role", "secondary");
  s12->setProperty("role", "secondary");
  cs->addWidget(s3);
  cs->addWidget(s12);
  cs->addStretch();
  root->addWidget(m_capsuleSettings);
  m_capsuleHint = new QLabel(QStringLiteral("标题和正文会在本机加密。封存和读信都需要连接密钥服务。"));
  m_capsuleHint->setProperty("muted", true);
  m_capsuleHint->setWordWrap(true);
  m_capsuleHint->hide();
  root->addWidget(m_capsuleHint);
  m_capsuleSettings->setVisible(false);
  connect(s3, &QPushButton::clicked, this, [this] { applyShortcut(3); });
  connect(s12, &QPushButton::clicked, this, [this] { applyShortcut(12); });
  connect(m_capsule, &QCheckBox::toggled, this, &EditorDialog::onCapsuleToggled);

  // 错误
  m_error = new QLabel();
  m_error->setObjectName(QStringLiteral("formError"));
  m_error->setWordWrap(true);
  m_error->setVisible(false);
  root->addWidget(m_error);

  // 保存
  auto* footer = new QHBoxLayout();
  footer->addStretch();
  auto* cancel = new QPushButton(QStringLiteral("取消"));
  cancel->setProperty("role", "secondary");
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  footer->addWidget(cancel);
  m_save = new QPushButton(QStringLiteral("保存日记"));
  m_save->setProperty("role", "primary");
  connect(m_save, &QPushButton::clicked, this, &EditorDialog::submit);
  footer->addWidget(m_save);
  shell->addLayout(footer);
}

void EditorDialog::onCapsuleToggled(bool checked) {
  m_capsuleSettings->setVisible(checked);
  m_capsuleHint->setVisible(checked);
  m_save->setText(checked ? QStringLiteral("封存这封信") : QStringLiteral("保存日记"));
}

void EditorDialog::applyShortcut(int months) {
  m_unlockDate->setDate(QDate::fromString(m_today, Qt::ISODate).addMonths(months));
}

void EditorDialog::setPaperChoice(const QString& key) {
  m_paperChoice->setCurrentIndex(qMax(0, m_paperChoice->findData(key)));
  m_body->setPaper(m_paperChoice->currentData().toString());
}

void EditorDialog::createNew(const QString& date, bool isCapsule) {
  m_result = DiaryEntry();
  m_result.date = date.isEmpty() ? m_today : date;
  m_saved = false;
  setWindowTitle(isCapsule ? QStringLiteral("写给未来") : QStringLiteral("写日记"));
  m_heading->setText(windowTitle());
  m_date->setDate(QDate::fromString(m_result.date, Qt::ISODate));
  m_title->clear();
  m_body->clear();
  m_capsule->setVisible(true);
  m_capsule->setChecked(isCapsule);
  m_capsuleSettings->setVisible(isCapsule);
  m_capsuleHint->setVisible(isCapsule);
  m_moodPicker->setMood(QString(), QString());
  setPaperChoice(m_result.paper);
  m_error->setVisible(false);
  m_title->setFocus();
}

void EditorDialog::editExisting(const DiaryEntry& entry) {
  m_result = entry;
  m_saved = false;
  setWindowTitle(QStringLiteral("编辑日记"));
  m_heading->setText(windowTitle());
  m_date->setDate(QDate::fromString(entry.date, Qt::ISODate));
  m_title->setText(entry.title);
  m_body->setPlainText(entry.body);
  m_capsule->setChecked(false);
  m_capsule->setVisible(false);
  m_capsuleSettings->setVisible(false);
  m_capsuleHint->hide();
  m_moodPicker->setMood(entry.moodEmoji, entry.mood);
  setPaperChoice(entry.paper);
  m_error->setVisible(false);
  m_title->setFocus();
}

void EditorDialog::gather() {
  m_result.date = m_date->date().toString(QStringLiteral("yyyy-MM-dd"));
  m_result.title = m_title->text().trimmed();
  m_result.body = m_body->toPlainText();
  m_result.moodEmoji = m_moodPicker->emoji();
  m_result.mood = m_moodPicker->legacyKey();
  m_result.paper = m_paperChoice->currentData().toString();
  if (m_capsule->isChecked()) m_result.unlockOn = m_unlockDate->date().toString(QStringLiteral("yyyy-MM-dd"));
  else m_result.unlockOn.clear();
}

bool EditorDialog::validate() {
  if (m_result.date > m_today) { m_error->setText(QStringLiteral("请选择今天或更早的记录日期。")); return false; }
  if (m_result.title.length() > 120) { m_error->setText(QStringLiteral("标题最多 120 字。")); return false; }
  if (m_result.body.length() > 50000) { m_error->setText(QStringLiteral("正文最多 50,000 字。")); return false; }
  if (m_result.title.isEmpty() && m_result.body.trimmed().isEmpty() &&
      m_result.mood.isEmpty() && m_result.moodEmoji.isEmpty()) {
    m_error->setText(QStringLiteral("写下一点内容，或选一个心情后再保存。")); return false;
  }
  if (!m_result.unlockOn.isEmpty()) {
    if (m_result.body.trimmed().isEmpty()) { m_error->setText(QStringLiteral("写下信件正文后再封存。")); return false; }
    if (m_result.unlockOn <= m_today) { m_error->setText(QStringLiteral("请选择明天或之后的拆信日期。")); return false; }
  }
  return true;
}

void EditorDialog::reject() {
  if (!m_sealing) QDialog::reject();
}

void EditorDialog::showSealMessage(const QString& message) {
  m_error->setText(message);
  m_error->show();
  if (auto* scroll = findChild<QScrollArea*>(QStringLiteral("mobileEditorScroll")))
    scroll->ensureWidgetVisible(m_error);
}

void EditorDialog::submit() {
  if (m_sealing) return;
  gather();
  m_error->hide();
  if (!validate()) { m_error->show(); return; }
  if (m_result.unlockOn.isEmpty()) {
    m_saved = true;
    accept();
    return;
  }

  const auto origin = ApiClient::instance().server();
  if (!m_pendingSeal || m_pendingSeal->fingerprint != capsule::fingerprint(m_result, origin))
    m_pendingSeal = capsule::prepare(m_result, origin);
  if (!m_pendingSeal) {
    showSealMessage(QStringLiteral("无法准备加密信件，请检查服务地址。正文仍在编辑器中。"));
    return;
  }

  m_sealing = true;
  setEnabled(false);
  showSealMessage(QStringLiteral("正在托管拆信密钥…"));
  capsule::deposit(*m_pendingSeal, this, [this](QString error) {
    m_sealing = false;
    setEnabled(true);
    if (!error.isEmpty()) {
      showSealMessage(error + QStringLiteral(" 正文仍在编辑器中，可再次尝试封存。"));
      return;
    }
    auto sealed = m_pendingSeal->entry;
    if (Database::instance().createEntry(sealed).isEmpty()) {
      showSealMessage(QStringLiteral("本机未能保存信件，正文仍在编辑器中。"));
      return;
    }
    m_pendingSeal.reset();
    m_result = std::move(sealed);
    m_saved = true;
    accept();
  });
}
