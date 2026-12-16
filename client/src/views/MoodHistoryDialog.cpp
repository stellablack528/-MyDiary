#include "MoodHistoryDialog.h"
#include "../Theme.h"
#include "../database/Database.h"
#include "../platform/FormFactor.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>
#include <array>
#include <functional>

namespace {
struct Tone { const char* label; const char* color; };
constexpr std::array tones{
  Tone{"开心", "#e8ad60"}, Tone{"放松", "#86aa86"}, Tone{"平常", "#b2a38a"},
  Tone{"期待", "#d5a482"}, Tone{"疲惫", "#a29bc2"}, Tone{"低落", "#859db7"},
  Tone{"自选", "#ca91a8"}, Tone{"有记录", "#c9bfb2"}, Tone{"未记录", nullptr},
};

int moodTone(const MoodDay& day) {
  const auto& emoji = day.emoji;
  if (!day.entries) return 8;
  if (emoji.isEmpty()) return 7;
  static const std::array<QStringList, 6> groups{
    QStringList{QStringLiteral("😄"), QStringLiteral("🥳"), QStringLiteral("😂"), QStringLiteral("🥰"),
                QStringLiteral("😋"), QStringLiteral("🤩"), QStringLiteral("🥹")},
    QStringList{QStringLiteral("🌿"), QStringLiteral("☀️"), QStringLiteral("😎"), QStringLiteral("☕")},
    QStringList{QStringLiteral("🙂"), QStringLiteral("😐"), QStringLiteral("🤔"), QStringLiteral("🤓")},
    QStringList{QStringLiteral("✨"), QStringLiteral("💪"), QStringLiteral("😮"), QStringLiteral("🫶")},
    QStringList{QStringLiteral("😴"), QStringLiteral("😬"), QStringLiteral("😵‍💫")},
    QStringList{QStringLiteral("😔"), QStringLiteral("😞"), QStringLiteral("😤"), QStringLiteral("😢")},
  };
  for (int i = 0; i < int(groups.size()); ++i) if (groups[i].contains(emoji)) return i;
  return 6;
}

QColor toneColor(int index) {
  return tones[index].color ? QColor(QLatin1String(tones[index].color)) : Theme::current().line;
}

QString describeDay(const QDate& date, const MoodDay& summary) {
  const QString stamp = date.toString(QStringLiteral("yyyy-MM-dd"));
  if (!summary.entries) return QStringLiteral("%1  没有记录").arg(stamp);
  if (summary.emoji.isEmpty()) return QStringLiteral("%1  %2 条记录").arg(stamp).arg(summary.entries);
  return QStringLiteral("%1  %2  %3 条记录").arg(stamp, summary.emoji).arg(summary.entries);
}

class MonthGrid final : public QWidget {
public:
  MonthGrid(int month, const MoodHistory& data, std::function<void(const QString&)> showDay, QWidget* parent)
    : QWidget(parent), m_month(month), m_data(data), m_showDay(std::move(showDay)) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumWidth(115);
    setFixedHeight(124);
    setObjectName(QStringLiteral("moodMonthGrid%1").arg(month));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAccessibleDescription(QStringLiteral("用方向键选择日期，查看当天的心情。"));
  }

  void setYear(int year) {
    m_start = QDate(year, m_month, 1);
    m_selected = 0;
    setAccessibleName(m_start.toString(QStringLiteral("yyyy年M月")));
    update();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    if (!m_start.isValid()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& theme = Theme::current();
    p.setPen(theme.ink);
    p.drawText(QRect(5, 1, width() - 10, 22), Qt::AlignVCenter, QStringLiteral("%1 月").arg(m_month));
    for (int day = 1; day <= m_start.daysInMonth(); ++day) {
      const auto info = m_data.day(m_start.addDays(day - 1));
      const QRectF rect = cell(day);
      p.setBrush(toneColor(moodTone(info)));
      p.setPen(day == m_selected ? QPen(theme.ink, 1.7) : QPen(Qt::NoPen));
      p.drawRoundedRect(rect, 3, 3);
    }
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    const int day = at(event->position());
    if (day) setToolTip(describeDay(m_start.addDays(day - 1), m_data.day(m_start.addDays(day - 1))));
    else setToolTip({});
  }

  void mousePressEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton) {
      const int day = at(event->position());
      if (day) {
        setFocus(Qt::MouseFocusReason);
        select(day);
        event->accept();
        return;
      }
    }
    QWidget::mousePressEvent(event);
  }

  void keyPressEvent(QKeyEvent* event) override {
    if (!m_start.isValid()) return;
    int step = 0;
    switch (event->key()) {
      case Qt::Key_Left: step = -1; break;
      case Qt::Key_Right: step = 1; break;
      case Qt::Key_Up: step = -7; break;
      case Qt::Key_Down: step = 7; break;
      default: QWidget::keyPressEvent(event); return;
    }
    select(m_selected ? qBound(1, m_selected + step, m_start.daysInMonth()) : 1);
    event->accept();
  }

  void focusOutEvent(QFocusEvent* event) override {
    m_selected = 0;
    update();
    QWidget::focusOutEvent(event);
  }

private:
  QRectF cell(int day) const {
    const int slot = m_start.dayOfWeek() + day - 2;
    const qreal column = (width() - 10.0) / 7;
    return {5 + slot % 7 * column, 27.0 + slot / 7 * 15.0, column - 3, 12};
  }

  int at(const QPointF& pos) const {
    for (int day = 1; day <= m_start.daysInMonth(); ++day) if (cell(day).contains(pos)) return day;
    return 0;
  }

  void select(int day) {
    m_selected = day;
    const auto date = m_start.addDays(day - 1);
    const auto details = describeDay(date, m_data.day(date));
    setAccessibleName(details);
    m_showDay(details);
    update();
  }

  const int m_month;
  const MoodHistory& m_data;
  const std::function<void(const QString&)> m_showDay;
  QDate m_start;
  int m_selected = 0;
};

QLabel* textLabel(const QString& text, QWidget* parent = nullptr) {
  auto* label = new QLabel(text, parent);
  label->setTextFormat(Qt::PlainText);
  label->setWordWrap(true);
  return label;
}
}

MoodHistoryDialog::MoodHistoryDialog(const MoodHistory& history, const QDate& today, QWidget* parent)
  : QDialog(parent), m_history(history) {
  const bool compact = FormFactor::compact();
  setObjectName(QStringLiteral("moodHistoryDialog"));
  setWindowTitle(QStringLiteral("心情光谱与月报"));
  resize(compact ? 380 : 820, compact ? 700 : 690);
#ifdef Q_OS_ANDROID
  setWindowState(windowState() | Qt::WindowMaximized);
#endif

  auto* outer = new QVBoxLayout(this);
  auto* header = new QHBoxLayout;
  auto* title = textLabel(windowTitle(), this);
  title->setObjectName(QStringLiteral("dialogTitle"));
  header->addWidget(title, 1);
  auto* year = new QComboBox(this);
  year->setObjectName(QStringLiteral("moodHistoryYear"));
  year->setAccessibleName(QStringLiteral("年份"));
  const int firstYear = m_history.firstYear(today.addMonths(-1).year());
  for (int y = today.year(); y >= firstYear; --y)
    year->addItem(QStringLiteral("%1 年").arg(y), y);
  header->addWidget(year);
  outer->addLayout(header);

  auto* tabs = new QTabWidget(this);
  tabs->setObjectName(QStringLiteral("moodHistoryTabs"));
  outer->addWidget(tabs, 1);

  auto* yearPage = new QWidget;
  yearPage->setObjectName(QStringLiteral("moodYearPage"));
  auto* yearLayout = new QVBoxLayout(yearPage);
  yearLayout->setContentsMargins(5, 8, 5, 5);
  auto* details = textLabel(QStringLiteral("选中一天查看记录。"), yearPage);
  details->setObjectName(QStringLiteral("moodDayDetails"));
  details->setMinimumHeight(30);
  yearLayout->addWidget(details);
  auto* scroll = new QScrollArea(yearPage);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  if (compact) QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
  auto* sheet = new QWidget(scroll);
  sheet->setObjectName(QStringLiteral("moodYearSheet"));
  auto* monthsLayout = new QGridLayout(sheet);
  monthsLayout->setContentsMargins(2, 0, 2, 0);
  monthsLayout->setSpacing(7);
  std::array<MonthGrid*, 12> grids{};
  const int columns = compact ? 2 : 4;
  for (int i = 0; i < int(grids.size()); ++i) {
    auto* card = new QFrame(sheet);
    card->setProperty("panel", true);
    auto* box = new QVBoxLayout(card);
    box->setContentsMargins(5, 3, 5, 3);
    grids[i] = new MonthGrid(i + 1, m_history, [details](const QString& label) { details->setText(label); }, card);
    box->addWidget(grids[i]);
    monthsLayout->addWidget(card, i / columns, i % columns);
  }
  monthsLayout->setRowStretch(int(grids.size()) / columns, 1);
  scroll->setWidget(sheet);
  yearLayout->addWidget(scroll, 1);

  auto* legend = new QGridLayout;
  for (int i = 0; i < int(tones.size()); ++i) {
    auto* swatch = new QLabel(yearPage);
    swatch->setFixedSize(10, 10);
    swatch->setStyleSheet(QStringLiteral("background: %1; border-radius: 2px").arg(toneColor(i).name()));
    auto* key = new QHBoxLayout;
    key->addWidget(swatch);
    key->addWidget(textLabel(QString::fromUtf8(tones[i].label), yearPage));
    key->addStretch();
    legend->addLayout(key, i / 3, i % 3);
  }
  yearLayout->addLayout(legend);
  tabs->addTab(yearPage, QStringLiteral("年度情绪光谱"));

  auto* reportPage = new QWidget;
  reportPage->setObjectName(QStringLiteral("moodReportPage"));
  auto* reportLayout = new QVBoxLayout(reportPage);
  auto* month = new QComboBox(reportPage);
  month->setObjectName(QStringLiteral("moodReportMonth"));
  month->setAccessibleName(QStringLiteral("月报月份"));
  reportLayout->addWidget(month, 0, Qt::AlignLeft);
  auto* reportState = textLabel({}, reportPage);
  reportState->setObjectName(QStringLiteral("moodReportState"));
  reportState->setProperty("muted", true);
  reportLayout->addWidget(reportState);
  auto* cards = new QScrollArea(reportPage);
  cards->setFrameShape(QFrame::NoFrame);
  cards->setWidgetResizable(true);
  if (compact) QScroller::grabGesture(cards->viewport(), QScroller::TouchGesture);
  auto* cardSheet = new QWidget(cards);
  cardSheet->setObjectName(QStringLiteral("moodReportSheet"));
  auto* cardLayout = new QVBoxLayout(cardSheet);
  cardLayout->setContentsMargins(0, 2, 0, 2);
  auto metric = [cardLayout, cardSheet](const QString& name, const QString& objectName) {
    auto* card = new QFrame(cardSheet);
    card->setProperty("panel", true);
    auto* layout = new QVBoxLayout(card);
    auto* eyebrow = textLabel(name, card);
    eyebrow->setObjectName(QStringLiteral("eyebrow"));
    layout->addWidget(eyebrow);
    auto* value = textLabel({}, card);
    value->setObjectName(objectName);
    value->setProperty("moodMetric", true);
    layout->addWidget(value);
    cardLayout->addWidget(card);
    return value;
  };
  auto* days = metric(QStringLiteral("记录天数"), QStringLiteral("monthlyRecordedDays"));
  auto* mood = metric(QStringLiteral("最常出现的心情"), QStringLiteral("monthlyTopMood"));
  auto* time = metric(QStringLiteral("最晚写作时刻"), QStringLiteral("monthlyLatestTime"));
  cardLayout->addStretch();
  cards->setWidget(cardSheet);
  reportLayout->addWidget(cards, 1);
  tabs->addTab(reportPage, QStringLiteral("月度心灵小报"));

  const QDate current(today.year(), today.month(), 1);
  const auto showReport = [this, year, month, current, reportState, days, mood, time] {
    if (month->currentIndex() < 0) return;
    const QDate key(year->currentData().toInt(), month->currentData().toInt(), 1);
    const auto saved = key < current ? Database::instance().moodReport(key) : std::nullopt;
    const auto summary = saved.value_or(m_history.summarize(key));
    reportState->setText(key == current ? QStringLiteral("截至今天")
      : (saved ? QStringLiteral("已生成 · 本机记录") : QStringLiteral("本月记录")));
    days->setText(QStringLiteral("%1 天").arg(summary.recordedDays));
    mood->setText(summary.topMoods.isEmpty() ? QStringLiteral("没有记录心情")
      : QStringLiteral("%1  ·  %2%3 天").arg(summary.topMoods.join(QStringLiteral("  ")),
          summary.topMoods.size() > 1 ? QStringLiteral("各 ") : QString()).arg(summary.topMoodDays));
    time->setText(summary.latestWriting.isValid() ? summary.latestWriting.toString(QStringLiteral("M 月 d 日  HH:mm"))
                                                   : QStringLiteral("没有写作时间"));
  };
  const auto showYear = [year, month, current, grids, details, showReport] {
    const int y = year->currentData().toInt();
    const int requested = month->currentData().toInt();
    for (auto* grid : grids) grid->setYear(y);
    details->setText(QStringLiteral("选中一天查看记录。"));
    const QSignalBlocker block(month);
    month->clear();
    const int last = y == current.year() ? current.month() : 12;
    for (int i = last; i >= 1; --i) month->addItem(QStringLiteral("%1 月").arg(i), i);
    const int index = month->findData(requested ? requested : current.addMonths(-1).month());
    month->setCurrentIndex(qMax(0, index));
    showReport();
  };
  connect(year, &QComboBox::currentIndexChanged, this, showYear);
  connect(month, &QComboBox::currentIndexChanged, this, showReport);
  showYear();

  auto* close = new QPushButton(QStringLiteral("完成"), this);
  close->setProperty("role", "primary");
  outer->addWidget(close, 0, Qt::AlignRight);
  connect(close, &QPushButton::clicked, this, &QDialog::accept);
}
