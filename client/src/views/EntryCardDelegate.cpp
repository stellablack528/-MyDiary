#include "EntryCardDelegate.h"
#include "MoodPicker.h"
#include "../Theme.h"

#include <QPainter>

EntryCardDelegate::EntryCardDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize EntryCardDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex& idx) const {
  return QSize(180, idx.data(CapsuleState).isValid() ? 104 : 96);
}

void EntryCardDelegate::paint(QPainter* painter, const QStyleOptionViewItem& opt, const QModelIndex& idx) const {
  const auto& pal = Theme::current();
  const bool capsule = idx.data(CapsuleState).isValid();
  const bool active = opt.state & (QStyle::State_MouseOver | QStyle::State_Selected);
  const QRect card = opt.rect.adjusted(1, 1, -2, -8);
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setPen(QPen(active ? pal.focus : pal.line, 1));
  painter->setBrush(active ? pal.writingPaper : pal.paper);
  painter->drawRoundedRect(QRectF(card).adjusted(.5, .5, -.5, -.5), 11, 11);

  int left = card.left() + 15;
  if (capsule) {
    const QRect tile(left, card.center().y() - 25, 50, 50);
    painter->setPen(Qt::NoPen);
    painter->setBrush(pal.stampFill);
    painter->drawRoundedRect(tile, 10, 10);
    Theme::icon(Theme::Icon::Letter, pal.stampInk, 23).paint(painter, tile);
    left += 64;
  }
  const int right = card.right() - 38;
  const int textWidth = qMax(0, right - left);
  auto drawLine = [&](const QString& text, int x, int y, int h, const QColor& color, const QFont& font) {
    painter->setPen(color);
    painter->setFont(font);
    const QFontMetrics metrics(font);
    painter->drawText(QRect(x, y, qMax(0, right - x), h), Qt::AlignVCenter,
                      metrics.elidedText(text, Qt::ElideRight, qMax(0, right - x)));
  };

  QFont small = opt.font;
  small.setPixelSize(12);
  const int top = card.top() + (capsule ? 14 : 10);
  const QString emoji = idx.data(Mood).toString();
  if (!emoji.isEmpty()) {
    painter->setPen(pal.ink);
    painter->setFont(MoodPicker::emojiFont(15));
    painter->drawText(QRect(left, top, 20, 19), Qt::AlignCenter, emoji);
  }
  drawLine(idx.data(Meta).toString(), left + (emoji.isEmpty() ? 0 : 23), top, 19, pal.muted, small);
  drawLine(idx.data().toString(), left, top + 19, 25, pal.ink, Theme::serif(19));
  const bool ready = idx.data(CapsuleState).toString() == QStringLiteral("ready");
  drawLine(idx.data(Preview).toString(), left, top + 46, 18, ready ? pal.stampInk : pal.muted, small);
  if (textWidth > 0) {
    const QPointF center(card.right() - 19, card.center().y());
    painter->setPen(QPen(active ? pal.accent : pal.muted, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->drawPolyline(QPolygonF{center + QPointF(-2, -4), center + QPointF(2, 0), center + QPointF(-2, 4)});
  }
  painter->restore();
}
