#include "EnvelopeWidget.h"
#include "../Theme.h"

#include <QPainter>
#include <QPainterPath>

EnvelopeWidget::EnvelopeWidget(QWidget* parent) : QWidget(parent) {
  setMinimumHeight(206);
}

void EnvelopeWidget::setStatus(const QString& status, int daysLeft, const QString& unlockOn) {
  m_status = status;
  m_daysLeft = daysLeft;
  m_unlockOn = unlockOn;
  update();
}

void EnvelopeWidget::paintEvent(QPaintEvent*) {
  const Palette& pal = Theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF card = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
  p.setPen(QPen(pal.envelopeLine, 1));
  p.setBrush(pal.envelopeFill);
  p.drawRoundedRect(card, 14, 14);

  const QPointF center(card.center().x(), card.center().y() - 28);
  const QRectF paper(center.x() - 52, center.y() - 32, 104, 64);
  p.setBrush(pal.paper);
  p.drawRoundedRect(paper, 6, 6);
  const QPointF fold(center.x(), paper.top() + 34);
  QPainterPath flap;
  flap.moveTo(paper.topLeft() + QPointF(2, 4));
  flap.lineTo(fold);
  flap.lineTo(paper.topRight() + QPointF(-2, 4));
  p.setPen(QPen(pal.envelopeLine, 1.2));
  p.drawPath(flap);
  p.drawLine(paper.bottomLeft() + QPointF(3, -3), fold + QPointF(-18, -9));
  p.drawLine(paper.bottomRight() + QPointF(-3, -3), fold + QPointF(18, -9));

  p.setPen(QPen(pal.stampInk, 1.2));
  p.setBrush(pal.stampFill);
  p.drawEllipse(fold, 11, 11);
  Theme::icon(Theme::Icon::Letter, pal.stampInk, 12).paint(&p, QRect(fold.toPoint() - QPoint(6, 6), QSize(12, 12)));

  const bool ready = m_status == QStringLiteral("ready");
  const QString status = ready ? QStringLiteral("可以拆信了") :
    m_status == QStringLiteral("opened") ? QStringLiteral("已拆封") :
    QStringLiteral("距离拆信还有 %1 天").arg(m_daysLeft);
  p.setPen(ready ? pal.stampInk : pal.ink);
  p.setFont(Theme::serif(19));
  p.drawText(QRectF(card.left(), paper.bottom() + 13, card.width(), 26), Qt::AlignCenter, status);
  QFont detail = font();
  detail.setPixelSize(12);
  p.setFont(detail);
  p.setPen(pal.muted);
  p.drawText(QRectF(card.left(), paper.bottom() + 43, card.width(), 19), Qt::AlignCenter,
             QStringLiteral("拆信日期  ") + m_unlockOn);
}
