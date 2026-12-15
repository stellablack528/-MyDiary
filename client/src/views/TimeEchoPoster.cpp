#include "TimeEchoPoster.h"
#include "../Theme.h"
#include "MoodPicker.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QFile>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QTextDocument>
#include <cmath>

namespace {
constexpr int canvasWidth = 1120;
constexpr int margin = 56;
constexpr int gutter = 26;
constexpr int panelWidth = (canvasWidth - 2 * margin - gutter) / 2;
constexpr int inner = 32;
constexpr int textWidth = panelWidth - 2 * inner;
constexpr int panelsTop = 272;
constexpr int maxHeight = 12000;

void layoutText(QTextDocument& document, const QString& text, const QFont& font) {
  document.setDocumentMargin(0);
  document.setDefaultFont(font);
  document.setPlainText(text);
  auto option = document.defaultTextOption();
  option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
  document.setDefaultTextOption(option);
  document.setTextWidth(textWidth);
}

void drawTextDocument(QPainter& painter, QTextDocument& document, QPointF at, const QColor& color) {
  painter.save();
  painter.translate(at);
  QAbstractTextDocumentLayout::PaintContext context;
  context.palette.setColor(QPalette::Text, color);
  document.documentLayout()->draw(&painter, context);
  painter.restore();
}

void drawHeader(QPainter& painter, const Palette& palette, const EchoPanel& original, const EchoPanel& reply) {
  const QRectF frame(margin, 44, canvasWidth - 2 * margin, 198);
  const QPixmap art(QStringLiteral(":/diary/") + Theme::key() + QStringLiteral(".jpg"));
  painter.save();
  QPainterPath cover;
  cover.addRoundedRect(frame, 16, 16);
  painter.setClipPath(cover);
  painter.fillRect(frame, palette.hero);
  if (!art.isNull()) {
    const double illustrationWidth = frame.width() * 0.50;
    const QRectF target(frame.right() - illustrationWidth, frame.top(), illustrationWidth, frame.height());
    const double sourceHeight = qMin<double>(art.height(), art.width() * target.height() / target.width());
    const QRectF source(0, (art.height() - sourceHeight) * 0.54, art.width(), sourceHeight);
    painter.drawPixmap(target, art, source);
    QLinearGradient dissolve(target.left(), 0, target.left() + target.width() * 0.44, 0);
    auto clear = palette.hero;
    clear.setAlpha(0);
    dissolve.setColorAt(0, palette.hero);
    dissolve.setColorAt(1, clear);
    painter.fillRect(target, dissolve);
  }
  painter.setPen(palette.ink);
  painter.setFont(Theme::serif(56));
  painter.drawText(QRectF(frame.x() + 34, frame.y() + 43, 440, 75),
                   Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("时光回响"));
  auto font = QApplication::font();
  font.setPixelSize(23);
  painter.setFont(font);
  painter.setPen(palette.muted);
  painter.drawText(QRectF(frame.x() + 36, frame.y() + 128, 395, 30), Qt::AlignLeft | Qt::AlignVCenter,
                   original.date + QStringLiteral("  →  ") + reply.date);
  painter.restore();
}

void drawPanel(QPainter& painter, QRectF area, const EchoPanel& panel, const Palette& palette,
               const QColor& fill, QTextDocument& title, QTextDocument& body, qreal titleHeight) {
  painter.setBrush(fill);
  painter.setPen(QPen(palette.line, 1.5));
  painter.drawRoundedRect(area, 13, 13);

  const auto left = area.left() + inner;
  const auto top = area.top();
  auto font = QApplication::font();
  font.setPixelSize(19);
  font.setBold(true);
  painter.setFont(font);
  painter.setPen(palette.accent);
  painter.drawText(QRectF(left, top + 26, textWidth, 28), Qt::AlignLeft | Qt::AlignVCenter, panel.label);
  font.setBold(false);
  painter.setFont(font);
  painter.setPen(palette.muted);
  painter.drawText(QRectF(left, top + 62, textWidth - 48, 25), Qt::AlignLeft | Qt::AlignVCenter, panel.date);
  if (!panel.mood.isEmpty()) {
    painter.setFont(MoodPicker::emojiFont(23));
    painter.drawText(QRectF(left + textWidth - 44, top + 60, 44, 30),
                     Qt::AlignRight | Qt::AlignVCenter, panel.mood);
  }
  drawTextDocument(painter, title, QPointF(left, top + 102), palette.ink);
  const auto rule = top + 121 + titleHeight;
  painter.setPen(palette.line);
  painter.drawLine(QPointF(left, rule), QPointF(left + textWidth, rule));
  drawTextDocument(painter, body, QPointF(left, rule + 20), palette.ink);
}
}

QImage TimeEchoPoster::render(const EchoPanel& original, const EchoPanel& reply) {
  auto bodyFont = QApplication::font();
  bodyFont.setPixelSize(23);
  QTextDocument leftTitle, rightTitle, leftBody, rightBody;
  layoutText(leftTitle, original.title, Theme::serif(31));
  layoutText(rightTitle, reply.title, Theme::serif(31));
  layoutText(leftBody, original.body, bodyFont);
  layoutText(rightBody, reply.body, bodyFont);
  const auto titleHeight = qMax(leftTitle.size().height(), rightTitle.size().height());
  const auto bodyHeight = qMax(leftBody.size().height(), rightBody.size().height());
  const int panelHeight = qMax(360, int(std::ceil(176 + titleHeight + bodyHeight)));
  const int height = panelsTop + panelHeight + 80;
  if (height > maxHeight) return {};

  const auto& palette = Theme::current();
  QImage poster(canvasWidth, height, QImage::Format_RGB32);
  if (poster.isNull()) return {};
  poster.fill(palette.page);
  QPainter painter(&poster);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  drawHeader(painter, palette, original, reply);
  drawPanel(painter, QRectF(margin, panelsTop, panelWidth, panelHeight), original, palette,
            palette.paper, leftTitle, leftBody, titleHeight);
  drawPanel(painter, QRectF(margin + panelWidth + gutter, panelsTop, panelWidth, panelHeight), reply, palette,
            palette.writingPaper, rightTitle, rightBody, titleHeight);
  painter.setPen(palette.muted);
  bodyFont.setPixelSize(18);
  painter.setFont(bodyFont);
  painter.drawText(QRect(0, height - 54, canvasWidth, 28), Qt::AlignCenter, QStringLiteral("心屿日记  SoulHarbor"));
  return poster;
}

bool TimeEchoPoster::save(const QImage& poster, const QString& path) {
#ifdef Q_OS_ANDROID
  if (path.startsWith(QStringLiteral("content://"))) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           poster.save(&file, "PNG") && file.flush();
  }
#endif
  QSaveFile file(path);
  return file.open(QIODevice::WriteOnly) && poster.save(&file, "PNG") && file.commit();
}
