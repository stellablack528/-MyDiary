#include "PenStrokeItem.h"
#include <QJsonArray>
#include <QPainter>
#include <QStyleOptionGraphicsItem>

PenStrokeItem::PenStrokeItem() {
  setFlags(ItemIsSelectable | ItemIsMovable | ItemSendsGeometryChanges);
  setZValue(0);
}

void PenStrokeItem::appendPoint(const QPointF& scenePos) {
  // item pos=(0,0) ⇒ item 局部坐标 == scene 坐标；移动靠后续 setPos 平移
  const QPointF p = mapFromScene(scenePos);
  prepareGeometryChange();
  if (m_first) { m_path.moveTo(p); m_first = false; }
  else m_path.lineTo(p);
}

QRectF PenStrokeItem::boundingRect() const {
  const qreal pad = m_width / 2 + 2;
  return m_path.boundingRect().adjusted(-pad, -pad, pad, pad);
}

void PenStrokeItem::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  QPen pen(m_color);
  pen.setWidthF(m_width);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  p->setPen(pen);
  p->setBrush(Qt::NoBrush);
  p->drawPath(m_path);
  if (isSelected()) {
    p->setPen(QPen(QColor(0, 120, 215), 1, Qt::DashLine));
    p->drawRect(boundingRect());
  }
  p->restore();
}

QJsonObject PenStrokeItem::toJson() const {
  QJsonObject o;
  o["type"] = QStringLiteral("stroke");
  o["color"] = m_color.name();
  o["width"] = m_width;
  o["x"] = pos().x();
  o["y"] = pos().y();
  o["z"] = zValue();
  QJsonArray pts;
  for (int i = 0; i < m_path.elementCount(); ++i) {
    const auto e = m_path.elementAt(i);
    QJsonObject pt;
    pt["x"] = e.x;
    pt["y"] = e.y;
    pts.append(pt);
  }
  o["points"] = pts;
  return o;
}

PenStrokeItem* PenStrokeItem::fromJson(const QJsonObject& o) {
  auto* it = new PenStrokeItem;
  it->m_color = QColor(o["color"].toString(QStringLiteral("#4A2E1B")));
  it->m_width = o["width"].toDouble(3.0);
  QPainterPath path;
  const QJsonArray pts = o["points"].toArray();
  for (int i = 0; i < pts.size(); ++i) {
    const QJsonObject pt = pts[i].toObject();
    const QPointF p(pt["x"].toDouble(), pt["y"].toDouble());
    if (i == 0) path.moveTo(p); else path.lineTo(p);
  }
  it->m_path = path;
  it->m_first = pts.isEmpty();
  it->prepareGeometryChange();
  it->setPos(o["x"].toDouble(0), o["y"].toDouble(0));
  it->setZValue(o["z"].toDouble(0));
  return it;
}
