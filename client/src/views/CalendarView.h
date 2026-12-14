#pragma once
#include <QDate>
#include <QMap>
#include <QString>
#include <QVector>
#include <QWidget>

class CalendarView : public QWidget {
  Q_OBJECT
public:
  explicit CalendarView(QWidget* parent = nullptr);

  void setMonth(const QDate& firstOfMonth);
  void setMarks(const QMap<QString, QString>& marks);
  void setSelectedDate(const QString& date);
  void setToday(const QDate& today);

  QDate month() const { return m_month; }
  QString selectedDate() const { return m_selected; }

signals:
  void monthChanged(int year, int month);
  void dateSelected(const QString& date); // 空串表示取消选择

protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void leaveEvent(QEvent*) override;
  void resizeEvent(QResizeEvent*) override;

private:
  QDate m_month;
  QDate m_today;
  QString m_selected;
  QMap<QString, QString> m_marks;
  QVector<QRect> m_cells;
  QRect m_prevRect;
  QRect m_nextRect;
  int m_hover = -1;

  void recompute();
  int dayOfCell(int index) const;      // 1..31 或 -1
  QString dateOfCell(int index) const;  // "yyyy-MM-dd" 或空
  int cellAt(const QPoint& pos) const;
};
