#include "JournalPaper.h"
#include "../Theme.h"

#include <QPaintEvent>
#include <QPainter>
#include <QTextBlock>
#include <QTextLayout>
#include <cmath>

namespace {
void drawRules(QPainter& painter, const QRectF& bounds, const QString& key, qreal first, int spacing) {
  if (key == QStringLiteral("plain") || bounds.isEmpty()) return;

  const bool dots = key == QStringLiteral("dots");
  QColor rules = Theme::current().focus;
  rules.setAlpha(dots ? 130 : 108);
  first += std::ceil((bounds.top() - first) / spacing) * spacing;
  if (dots) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(rules);
    for (qreal y = first; y < bounds.bottom(); y += spacing)
      for (qreal x = bounds.left(); x < bounds.right(); x += spacing)
        painter.drawEllipse(QPointF(x, y), 1, 1);
    return;
  }

  painter.setPen(QPen(rules, 0));
  for (qreal y = first; y < bounds.bottom(); y += spacing)
    painter.drawLine(QPointF(bounds.left(), y), QPointF(bounds.right(), y));
  if (key == QStringLiteral("grid"))
    for (qreal x = bounds.left(); x < bounds.right(); x += spacing)
      painter.drawLine(QPointF(x, bounds.top()), QPointF(x, bounds.bottom()));
}
} // namespace

JournalPaper::JournalPaper(QWidget* parent) : QPlainTextEdit(parent) {
  viewport()->setAutoFillBackground(false);
  viewport()->setAttribute(Qt::WA_OpaquePaintEvent, false);
}

const QList<QPair<QString, QString>>& JournalPaper::styles() {
  static const QList<QPair<QString, QString>> values = {
    {QStringLiteral("plain"), QStringLiteral("留白")},
    {QStringLiteral("lined"), QStringLiteral("单横线")},
    {QStringLiteral("grid"), QStringLiteral("方格")},
    {QStringLiteral("dots"), QStringLiteral("点阵")},
  };
  return values;
}

QIcon JournalPaper::swatch(const QString& key) {
  QPixmap image(56, 40);
  image.setDevicePixelRatio(2);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Theme::current().focus);
  painter.setBrush(Theme::current().writingPaper);
  painter.drawRoundedRect(QRectF(1, 1, 26, 18), 3, 3);
  drawRules(painter, QRectF(4, 4, 20, 13), key, 5, 5);
  painter.end();
  return QIcon(image);
}

void JournalPaper::setPaper(const QString& key) {
  if (key == m_paper) return;
  m_paper = QStringLiteral("plain");
  for (const auto& [style, label] : styles()) {
    if (style != key) continue;
    m_paper = style;
    break;
  }
  viewport()->update();
}

void JournalPaper::paintEvent(QPaintEvent* event) {
  if (m_paper != QStringLiteral("plain")) {
    QPainter painter(viewport());
    painter.setClipRegion(event->region());
    QRectF bounds = QRectF(viewport()->rect()).adjusted(4, 0, -5, 0);
    QTextBlock block = firstVisibleBlock();
    const qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
    int spacing = qMax(1, fontMetrics().lineSpacing());
    qreal next = top + spacing;
    if (m_paper == QStringLiteral("lined")) {
      // Mixed fonts and wrapped paragraphs can change the height of individual lines.
      QColor rules = Theme::current().focus;
      rules.setAlpha(108);
      painter.setPen(QPen(rules, 0));
      for (; block.isValid(); block = block.next()) {
        const qreal blockTop = blockBoundingGeometry(block).translated(contentOffset()).top();
        if (blockTop >= bounds.bottom()) break;
        const QTextLayout* layout = block.layout();
        for (int i = 0; i < layout->lineCount(); ++i) {
          const QTextLine line = layout->lineAt(i);
          const qreal y = blockTop + line.y() + line.height() - 1;
          if (y >= bounds.bottom()) break;
          if (y >= bounds.top())
            painter.drawLine(QPointF(bounds.left(), y), QPointF(bounds.right(), y));
          spacing = qMax(1, qRound(line.height()));
          next = y + spacing;
        }
      }
      bounds.setTop(block.isValid() ? bounds.bottom() : qMax(bounds.top(), next));
    }
    drawRules(painter, bounds, m_paper, next, spacing);
  }
  QPlainTextEdit::paintEvent(event);
}
