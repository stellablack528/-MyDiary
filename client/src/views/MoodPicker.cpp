#include "MoodPicker.h"
#include "../platform/FormFactor.h"

#include <QButtonGroup>
#include <QDialog>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBoundaryFinder>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
struct Choice { const char* emoji; const char* label; };
constexpr Choice choices[] = {
  {"😄", "开心"}, {"🌿", "放松"}, {"🙂", "平常"}, {"✨", "期待"}, {"😴", "疲惫"}, {"😔", "低落"},
  {"🥳", "庆祝"}, {"😂", "好笑"}, {"🥰", "喜欢"}, {"😋", "满足"}, {"🤩", "惊喜"}, {"🥹", "感动"},
  {"☀️", "轻松"}, {"😎", "自在"}, {"💪", "有干劲"}, {"🤓", "专注"}, {"🤔", "思考"}, {"😮", "意外"},
  {"☕", "休息"}, {"😐", "一般"}, {"😬", "紧张"}, {"😵‍💫", "忙乱"}, {"😤", "烦躁"}, {"😢", "难过"},
};
constexpr int quickChoiceCount = 6;

QIcon emojiIcon(const QString& emoji) {
  QPixmap image(44, 44);
  image.setDevicePixelRatio(2);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.setFont(MoodPicker::emojiFont(18));
  painter.drawText(QRect(0, 0, 22, 22), Qt::AlignCenter, emoji);
  painter.end();
  return QIcon(image);
}
} // namespace

MoodPicker::MoodPicker(QWidget* parent, bool narrow) : QWidget(parent) {
  const bool compact = narrow || FormFactor::compact();
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(6);
  auto* header = new QHBoxLayout;
  auto* heading = new QLabel(QStringLiteral("每日心情"));
  heading->setProperty("muted", true);
  header->addWidget(heading);
  header->addStretch();
  m_selection = new QLabel;
  m_selection->setFont(emojiFont(18));
  m_selection->setTextFormat(Qt::PlainText);
  header->addWidget(m_selection);
  m_clear = new QPushButton(QStringLiteral("清除"));
  m_clear->setAutoDefault(false);
  m_clear->setProperty("role", "link");
  connect(m_clear, &QPushButton::clicked, this, [this] { choose(QString()); });
  header->addWidget(m_clear);
  auto* grid = new QGridLayout;
  grid->setSpacing(6);
  const int columns = compact ? 3 : quickChoiceCount;
  m_choices = new QButtonGroup(this);
  for (int i = 0; i < quickChoiceCount; ++i) {
    const QString emoji = QString::fromUtf8(choices[i].emoji);
    auto* button = new QPushButton(emojiIcon(emoji), QString::fromUtf8(choices[i].label));
    button->setProperty("moodEmoji", emoji);
    button->setProperty("role", "mood");
    button->setCheckable(true);
    button->setAutoDefault(false);
    button->setIconSize(QSize(20, 20));
    m_choices->addButton(button);
    connect(button, &QPushButton::clicked, this, [this, emoji] { choose(emoji); });
    grid->addWidget(button, i / columns, i % columns);
  }
  auto* more = new QPushButton(QStringLiteral("自选 Emoji"));
  more->setProperty("role", "secondary");
  more->setAutoDefault(false);
  connect(more, &QPushButton::clicked, this, &MoodPicker::pickMore);
  if (compact) header->insertWidget(2, more);
  else grid->addWidget(more, 0, columns);
  column->addLayout(header);
  column->addLayout(grid);
  setMood(QString(), QString());
}

QString MoodPicker::displayEmoji(const QString& emoji, const QString& legacyKey) {
  if (!emoji.isEmpty()) return emoji;
  if (legacyKey == QStringLiteral("calm")) return QStringLiteral("🌿");
  if (legacyKey == QStringLiteral("sad")) return QStringLiteral("😔");
  if (legacyKey == QStringLiteral("heavy")) return QStringLiteral("😞");
  if (legacyKey == QStringLiteral("hopeful")) return QStringLiteral("✨");
  if (legacyKey == QStringLiteral("healing")) return QStringLiteral("🫶");
  return {};
}

QFont MoodPicker::emojiFont(int size) {
  QFont font;
  font.setFamilies({QStringLiteral("Segoe UI Emoji"), QStringLiteral("Noto Color Emoji"),
                    QStringLiteral("Apple Color Emoji")});
  font.setPixelSize(size);
  return font;
}

bool MoodPicker::acceptsEmoji(const QString& input) {
  const QString emoji = input.trimmed();
  if (emoji.isEmpty() || emoji.size() > 64) return false;
  QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme, emoji);
  if (boundaries.toNextBoundary() != emoji.size()) return false;
  static const QRegularExpression pictograph(
    QStringLiteral(R"(\p{Extended_Pictographic}|\p{Regional_Indicator}|^[#*0-9]\x{FE0F}?\x{20E3}$)"));
  if (pictograph.isValid()) return pictograph.match(emoji).hasMatch();
  const auto base = emoji.toUcs4().first();
  return (base >= 0x1F000 && base <= 0x1FAFF) || (base >= 0x2600 && base <= 0x27BF)
    || base == 0x00A9 || base == 0x00AE || emoji.endsWith(QChar(0x20E3));
}

void MoodPicker::setMood(const QString& emoji, const QString& legacyKey) {
  m_emoji = emoji;
  m_legacyKey = legacyKey;
  const QString visible = displayEmoji(emoji, legacyKey);
  m_choices->setExclusive(false);
  for (auto* button : m_choices->buttons())
    button->setChecked(button->property("moodEmoji").toString() == visible);
  m_choices->setExclusive(true);
  m_selection->setText(visible);
  m_selection->setVisible(!visible.isEmpty());
  m_clear->setVisible(!emoji.isEmpty() || !legacyKey.isEmpty());
}

void MoodPicker::choose(const QString& emoji) {
  setMood(emoji, QString());
}

void MoodPicker::pickMore() {
  const bool compact = FormFactor::compact();
  QDialog dialog(this);
  dialog.setWindowTitle(QStringLiteral("选择心情 Emoji"));
  dialog.setMinimumWidth(compact ? 300 : 460);
  auto* column = new QVBoxLayout(&dialog);
  column->setContentsMargins(compact ? QMargins(12, 12, 12, 12) : QMargins(20, 18, 20, 20));
  column->setSpacing(12);

  auto* row = new QHBoxLayout;
  auto* field = new QLineEdit;
  field->setMaxLength(64);
  field->setPlaceholderText(QStringLiteral("输入或粘贴一个 Emoji"));
  field->setAccessibleName(QStringLiteral("输入自选 Emoji"));
  row->addWidget(field, 1);
  auto* apply = new QPushButton(QStringLiteral("使用"));
  apply->setProperty("role", "primary");
  apply->setEnabled(false);
  row->addWidget(apply);
  column->addLayout(row);
#ifdef Q_OS_WIN
  auto* info = new QLabel(QStringLiteral("在输入框中按 Win + . 打开系统 Emoji 键盘"));
  info->setProperty("muted", true);
  column->addWidget(info);
#endif
  connect(field, &QLineEdit::textChanged, apply, [apply](const QString& value) {
    apply->setEnabled(acceptsEmoji(value));
  });
  connect(apply, &QPushButton::clicked, &dialog, [this, &dialog, field] {
    const auto value = field->text().trimmed();
    if (!acceptsEmoji(value)) return;
    choose(value);
    dialog.accept();
  });
  connect(field, &QLineEdit::returnPressed, apply, &QPushButton::click);
  auto* grid = new QGridLayout;
  grid->setSpacing(6);
  int index = 0;
  for (const auto& choice : choices) {
    const QString emoji = QString::fromUtf8(choice.emoji);
    auto* button = new QToolButton;
    button->setObjectName(QStringLiteral("moodTile"));
    button->setText(QString::fromUtf8(choice.label));
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setIcon(emojiIcon(emoji));
    button->setIconSize(QSize(22, 22));
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(button, &QToolButton::clicked, &dialog, [this, &dialog, emoji] {
      choose(emoji);
      dialog.accept();
    });
    const int columns = compact ? 4 : quickChoiceCount;
    grid->addWidget(button, index / columns, index % columns);
    ++index;
  }
  column->addLayout(grid);
  if (!compact) field->setFocus();
  else grid->itemAt(0)->widget()->setFocus();
  dialog.exec();
}
