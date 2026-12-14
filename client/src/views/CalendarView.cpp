#include "CalendarView.h"
#include "MoodPicker.h"
#include "../Theme.h"

#include <QMouseEvent>
#include <QPainter>

namespace {
constexpr int Pad = 15;
constexpr int GridTop = 101;
constexpr int LegendTop = 292;
}

CalendarView::CalendarView(QWidget* parent) : QWidget(parent) {
  setMouseTracking(true);
  setFixedSize(286, 326);
  setAccessibleName(QStringLiteral("心情日历"));
  m_today = QDate::currentDate();
  m_month = QDate(m_today.year(), m_today.month(), 1);
  m_cells.fill(QRect(), 42);
  recompute();
}

void CalendarView::setMonth(const QDate& firstOfMonth) {
  m_month = QDate(firstOfMonth.year(), firstOfMonth.month(), 1);
  m_hover = -1;
  recompute();
  update();
}

void CalendarView::setMarks(const QMap<QString, QString>& marks) {
  m_marks = marks;
  update();
}

void CalendarView::setSelectedDate(const QString& date) {
  m_selected = date;
  update();
}

void CalendarView::setToday(const QDate& today) {
  const bool showingCurrentMonth = m_month == QDate(m_today.year(), m_today.month(), 1);
  m_today = today;
  if (showingCurrentMonth) setMonth(today);
  else update();
}

void CalendarView::recompute() {
  const qreal cellW = (width() - Pad * 2 - 12) / 7.0;
  for (int row = 0; row < 6; ++row) {
    for (int column = 0; column < 7; ++column) {
      m_cells[row * 7 + column] = QRectF(Pad + column * (cellW + 2),
                                       GridTop + row * 31, cellW, 29).toRect();
    }
  }
  m_prevRect = QRect(width() - Pad - 52, 47, 23, 25);
  m_nextRect = QRect(width() - Pad - 24, 47, 23, 25);
}

int CalendarView::dayOfCell(int index) const {
  const int day = index - m_month.dayOfWeek() + 2;
  return day >= 1 && day <= m_month.daysInMonth() ? day : -1;
}

QString CalendarView::dateOfCell(int index) const {
  const int day = dayOfCell(index);
  return day <= 0 ? QString() : QDate(m_month.year(), m_month.month(), day).toString(Qt::ISODate);
}

int CalendarView::cellAt(const QPoint& pos) const {
  for (int i = 0; i < m_cells.size(); ++i)
    if (m_cells[i].contains(pos)) return i;
  return -1;
}

void CalendarView::paintEvent(QPaintEvent*) {
  const Palette& pal = Theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(pal.line, 1));
  p.setBrush(pal.paper);
  p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 13, 13);

  p.setFont(Theme::serif(21));
  p.setPen(pal.ink);
  p.drawText(QRect(Pad, 12, width() - Pad * 2, 28), Qt::AlignVCenter, QStringLiteral("心情日历"));
  QFont labelFont = font();
  labelFont.setBold(true);
  labelFont.setPixelSize(13);
  p.setFont(labelFont);
  p.drawText(QRect(Pad, 46, width() - 85, 26), Qt::AlignVCenter,
             QStringLiteral("%1 年 %2 月").arg(m_month.year()).arg(m_month.month()));

  const auto drawArrow = [&](const QRect& rect, bool next, bool enabled) {
    const QPointF center = rect.center();
    const int dir = next ? 1 : -1;
    p.setPen(QPen(enabled ? pal.ink : pal.line, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF{center + QPointF(-3 * dir, -4),
                             center + QPointF(1 * dir, 0), center + QPointF(-3 * dir, 4)});
  };
  drawArrow(m_prevRect, false, m_month > QDate(1, 1, 1));
  drawArrow(m_nextRect, true, m_month < QDate(m_today.year(), m_today.month(), 1));

  QFont small = font();
  small.setPixelSize(11);
  p.setFont(small);
  p.setPen(pal.muted);
  const QStringList weekdays = {QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三"),
    QStringLiteral("四"), QStringLiteral("五"), QStringLiteral("六"), QStringLiteral("日")};
  for (int column = 0; column < 7; ++column) {
    const QRect cell = m_cells[column];
    p.drawText(QRect(cell.left(), 77, cell.width(), 19), Qt::AlignCenter, weekdays[column]);
  }

  QFont dayFont = font();
  dayFont.setPixelSize(13);
  const QString today = m_today.toString(Qt::ISODate);
  for (int i = 0; i < m_cells.size(); ++i) {
    const QString date = dateOfCell(i);
    if (date.isEmpty()) continue;
    const QRect cell = m_cells[i];
    const bool future = date > today;
    const bool selected = date == m_selected;
    const bool marked = m_marks.contains(date);
    const QString emoji = m_marks.value(date);
    if (selected || (!future && m_hover == i) || date == today) {
      p.setBrush(selected ? QBrush(pal.dayFill) : (!future && m_hover == i ? QBrush(pal.soft) : QBrush(Qt::NoBrush)));
      p.setPen(date == today ? QPen(pal.focus, 1) : QPen(Qt::NoPen));
      p.drawRoundedRect(cell.adjusted(1, 1, -1, -1), 7, 7);
    }

    QColor ink = selected ? pal.dayInk : (future ? pal.muted : pal.ink);
    if (future) ink.setAlpha(160);
    p.setFont(dayFont);
    p.setPen(ink);
    const QRect number = emoji.isEmpty() ? cell.adjusted(0, 0, 0, marked ? -5 : 0)
      : QRect(cell.left(), cell.top() + 1, cell.width(), 14);
    p.drawText(number, Qt::AlignCenter, QString::number(dayOfCell(i)));
    if (!emoji.isEmpty()) {
      p.setFont(MoodPicker::emojiFont(13));
      p.drawText(QRect(cell.left(), cell.top() + 13, cell.width(), 16), Qt::AlignCenter, emoji);
    } else if (marked) {
      p.setPen(Qt::NoPen);
      p.setBrush(pal.focus);
      p.drawEllipse(QPointF(cell.center().x(), cell.bottom() - 4), 2.7, 2.7);
    }
  }

  p.setPen(pal.line);
  p.drawLine(Pad, LegendTop, width() - Pad, LegendTop);
  p.setFont(small);
  p.setPen(pal.muted);
  p.drawText(QRect(Pad, LegendTop + 7, width() - Pad * 2, 18), Qt::AlignVCenter,
             QStringLiteral("点击日期查看当天的日记"));
}

void CalendarView::mousePressEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) return;
  const QPoint point = event->position().toPoint();
  if (m_prevRect.contains(point) || m_nextRect.contains(point)) {
    const QDate target = m_month.addMonths(m_prevRect.contains(point) ? -1 : 1);
    if (target >= QDate(1, 1, 1) && target <= QDate(m_today.year(), m_today.month(), 1)) {
      setMonth(target);
      emit monthChanged(m_month.year(), m_month.month());
    }
    return;
  }
  const int index = cellAt(point);
  if (index < 0) return;
  const QString date = dateOfCell(index);
  if (date.isEmpty() || date > m_today.toString(Qt::ISODate)) return;
  setSelectedDate(date == m_selected ? QString() : date);
  emit dateSelected(m_selected);
}

void CalendarView::mouseMoveEvent(QMouseEvent* event) {
  const int index = cellAt(event->position().toPoint());
  const int hover = index >= 0 && dayOfCell(index) > 0 ? index : -1;
  if (hover != m_hover) {
    m_hover = hover;
    update();
  }
}

void CalendarView::leaveEvent(QEvent*) {
  m_hover = -1;
  update();
}

void CalendarView::resizeEvent(QResizeEvent* event) {
  recompute();
  QWidget::resizeEvent(event);
}
