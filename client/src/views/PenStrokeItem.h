#pragma once
#include <QColor>
#include <QGraphicsItem>
#include <QJsonObject>
#include <QPainterPath>

// 自由画图笔迹：一条贝塞尔折线，支持选中/移动/删除/橡皮擦。
// item 原点固定在 scene 原点，path 用 scene 坐标记录点，移动靠 setPos 平移整体。
class PenStrokeItem : public QGraphicsItem {
public:
  enum { Type = QGraphicsItem::UserType + 2 };
  int type() const override { return Type; }

  PenStrokeItem();

  QRectF boundingRect() const override;
  void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override;

  void appendPoint(const QPointF& scenePos);
  void setColor(const QColor& c) { m_color = c; }
  void setWidth(qreal w) { m_width = w; }
  QColor color() const { return m_color; }
  qreal width() const { return m_width; }

  QJsonObject toJson() const;
  static PenStrokeItem* fromJson(const QJsonObject& o);

private:
  QPainterPath m_path;
  QColor m_color{QColor("#4A2E1B")};
  qreal m_width = 3.0;
  bool m_first = true;
};
