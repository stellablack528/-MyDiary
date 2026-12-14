#include "HeroBanner.h"
#include "../Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>

HeroBanner::HeroBanner(QWidget* parent) : QWidget(parent), m_key(Theme::key()) {
  setMinimumHeight(208);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  m_fade.setDuration(370);
  m_fade.setStartValue(0.0);
  m_fade.setEndValue(1.0);
  m_fade.setEasingCurve(QEasingCurve::OutCubic);
  connect(&m_fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
  connect(&m_fade, &QVariantAnimation::finished, this, [this] {
    m_previous = QImage();
    update();
  });
}

void HeroBanner::setTheme(const QString& key, bool animate) {
  if (key == m_key) return;
  const QImage outgoing = animate ? blendedLayer() : QImage();
  m_fade.stop();
  m_key = key;
  m_previous = outgoing;
  m_current = makeLayer(key);
  if (!m_previous.isNull()) m_fade.start();
  update();
}

QImage HeroBanner::makeLayer(const QString& key) const {
  if (size().isEmpty()) return {};
  const auto it = Theme::palettes().constFind(key);
  const Palette& pal = it.value();
  const qreal dpr = devicePixelRatioF();
  QImage layer(size() * dpr, QImage::Format_ARGB32_Premultiplied);
  layer.setDevicePixelRatio(dpr);
  layer.fill(pal.hero);
  const QString asset = QStringLiteral(":/diary/%1.jpg").arg(key);
  QPixmap art;
  if (!QPixmapCache::find(asset, &art)) {
    art.load(asset);
    if (!art.isNull()) QPixmapCache::insert(asset, art);
  }
  if (art.isNull()) return layer;

  const bool winter = key == QStringLiteral("gingerbread");
  const bool coast = key == QStringLiteral("ocean");
  const qreal artWidth = width() * (coast ? .67 : .60);
  const QRectF target(width() - artWidth, 0, artWidth, height());
  // Keep the whole gingerbread figure in the banner's shallow crop.
  const qreal zoom = winter ? target.height() / (art.height() * .73)
                           : qMax(target.width() / art.width(), target.height() / art.height());
  const qreal visibleW = qMin(art.width() * zoom, target.width());
  const qreal left = width() - visibleW;
  const QRectF destination(left, 0, visibleW, height());
  const QRectF source(art.width() - visibleW / zoom,
                      (art.height() - height() / zoom) * (winter ? .60 : .53),
                      visibleW / zoom, height() / zoom);
  QPainter p(&layer);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.drawPixmap(destination, art, source);
  QLinearGradient fade(left, 0, left + visibleW * (winter ? .40 : .37), 0);
  fade.setColorAt(0, pal.hero);
  QColor clear = pal.hero;
  clear.setAlpha(0);
  fade.setColorAt(1, clear);
  p.fillRect(destination, fade);
  p.end();
  return layer;
}

QImage HeroBanner::blendedLayer() const {
  QImage layer = m_previous.isNull() ? m_current : m_previous;
  if (!m_previous.isNull()) {
    QPainter p(&layer);
    p.setOpacity(m_fade.currentValue().toReal());
    p.drawImage(QPoint(0, 0), m_current);
  }
  return layer;
}

void HeroBanner::resizeEvent(QResizeEvent* event) {
  m_fade.stop();
  m_previous = QImage();
  m_current = makeLayer(m_key);
  QWidget::resizeEvent(event);
}

void HeroBanner::paintEvent(QPaintEvent*) {
  if (m_current.isNull()) m_current = makeLayer(m_key);
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF bounds = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
  const qreal radius = m_key == QStringLiteral("botanical") ? 12 : 18;
  QPainterPath outline;
  outline.addRoundedRect(bounds, radius, radius);
  p.setClipPath(outline);
  p.drawImage(QPoint(0, 0), m_previous.isNull() ? m_current : m_previous);
  if (!m_previous.isNull()) {
    p.setOpacity(m_fade.currentValue().toReal());
    p.drawImage(QPoint(0, 0), m_current);
    p.setOpacity(1);
  }
  p.setClipping(false);
  p.setPen(Theme::palettes().constFind(m_key).value().heroLine);
  p.drawPath(outline);
}
