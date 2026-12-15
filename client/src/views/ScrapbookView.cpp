#include "ScrapbookView.h"
#include "PenStrokeItem.h"
#include "../Theme.h"
#include <QBuffer>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QImage>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSet>
#include <QStyleOptionGraphicsItem>
#include <QWheelEvent>
#include <QtMath>
#include <cmath>
#include <functional>
#include <utility>

namespace {
constexpr double kPi = 3.14159265358979323846;

QColor stickerColor(const QString& kind) {
  static const QMap<QString, QColor> m = {
    {"moon", QColor("#c9a227")}, {"star", QColor("#e0a96d")}, {"flower", QColor("#c78576")},
    {"heart", QColor("#d98a5f")}, {"coffee", QColor("#a97c50")}, {"bandaid", QColor("#7c95ae")},
    {"envelope", QColor("#9d4c2f")}, {"sun", QColor("#cf9751")},
  };
  return m.value(kind, QColor("#e0a96d"));
}

QString stickerSymbol(const QString& kind) {
  static const QMap<QString, QString> m = {
    {"moon", QStringLiteral("☾")}, {"star", QStringLiteral("★")}, {"flower", QStringLiteral("✿")},
    {"heart", QStringLiteral("♥")}, {"coffee", QStringLiteral("☕")}, {"bandaid", QStringLiteral("✚")},
    {"envelope", QStringLiteral("✉")}, {"sun", QStringLiteral("☀")},
  };
  return m.value(kind, QStringLiteral("★"));
}

class EditCommand final : public QUndoCommand {
public:
  EditCommand(const QString& text, std::function<void()> undo, std::function<void()> redo)
    : QUndoCommand(text), m_undo(std::move(undo)), m_redo(std::move(redo)) {}

  void undo() override { m_undo(); }
  void redo() override { m_redo(); }

private:
  std::function<void()> m_undo;
  std::function<void()> m_redo;
};

template<typename Value, typename Apply>
void recordEdit(QUndoStack& history, const QString& label, const Value& before, const Value& after, Apply apply) {
  if (before != after) {
    history.push(new EditCommand(label, [apply, before] { apply(before); },
                                      [apply, after] { apply(after); }));
  }
}

class MembershipCommand final : public QUndoCommand {
public:
  MembershipCommand(QGraphicsScene& scene, const QList<QGraphicsItem*>& items,
                    bool inserting, const QString& label)
    : QUndoCommand(label), m_scene(scene), m_inserting(inserting), m_detached(inserting) {
    for (auto* item : items) m_items.append({item, nullptr, item->isSelected()});
  }

  ~MembershipCommand() override {
    // The command that detached the items owns them until they rejoin the scene.
    if (m_detached) {
      for (const auto& state : m_items) delete state.item;
    }
  }

  void redo() override { m_inserting ? attach() : detach(); }
  void undo() override { m_inserting ? detach() : attach(); }

private:
  struct Item {
    QGraphicsItem* item;
    QGraphicsItem* above;
    bool selected;
  };

  void detach() {
    const auto ordered = m_scene.items(Qt::AscendingOrder);
    QSet<QGraphicsItem*> removing;
    for (const auto& state : m_items) removing.insert(state.item);
    m_items.clear();
    for (qsizetype i = 0; i < ordered.size(); ++i) {
      auto* item = ordered[i];
      if (!removing.contains(item)) continue;
      auto* above = i + 1 < ordered.size() ? ordered[i + 1] : nullptr;
      if (above && above->zValue() != item->zValue()) above = nullptr;
      m_items.append({item, above, item->isSelected()});
      m_scene.removeItem(item);
    }
    m_detached = true;
  }

  void attach() {
    for (auto it = m_items.crbegin(); it != m_items.crend(); ++it) {
      m_scene.addItem(it->item);
      if (it->above) it->item->stackBefore(it->above);
      it->item->setSelected(it->selected);
    }
    m_detached = false;
  }

  QGraphicsScene& m_scene;
  QList<Item> m_items;
  bool m_inserting;
  bool m_detached;
};
} // namespace

// ---------------------------------------------------------------------------
// ScrapItem
// ---------------------------------------------------------------------------

ScrapItem::ScrapItem(Kind kind) : m_kind(kind) {
  setFlags(ItemIsSelectable | ItemIsMovable | ItemSendsGeometryChanges);
  m_textColor = Theme::current().ink;
  m_fillColor = QColor("#fff8ec");
  recalc();
}

QRectF ScrapItem::boundingRect() const {
  return contentRect().adjusted(-m_margin, -m_margin, m_margin, m_margin);
}

void ScrapItem::setText(const QString& text) {
  m_text = text;
  QFont f(m_font);
  f.setPointSizeF(m_fontSize);
  QFontMetricsF fm(f);
  const QRectF br = fm.boundingRect(QRectF(0, 0, 240, 400), Qt::TextWordWrap | Qt::AlignLeft, text);
  prepareGeometryChange();
  m_natW = qMax(90.0, br.width() + 22);
  m_natH = qMax(40.0, br.height() + 22);
  recalc();
  update();
}

void ScrapItem::setSticker(const QString& kindName) {
  m_sticker = kindName;
  if (kindName.startsWith(QStringLiteral("tape"))) { m_natW = 100; m_natH = 30; }
  else { m_natW = 72; m_natH = 72; }
  prepareGeometryChange();
  recalc();
}

void ScrapItem::setPixmap(const QPixmap& pm, const QString& frame) {
  m_pixmap = pm;
  m_frame = frame;
  const qreal w = pm.width(), h = pm.height();
  if (frame == QStringLiteral("POLAROID")) { m_natW = w + 28; m_natH = h + 44; }
  else if (frame == QStringLiteral("TAPE")) { m_natW = w + 16; m_natH = h + 16; }
  else { m_natW = w; m_natH = h; }
  prepareGeometryChange();
  recalc();
}

void ScrapItem::paintText(QPainter* p) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  p->setPen(QPen(m_fillColor.darker(115), 1));
  p->setBrush(m_fillColor);
  p->drawRoundedRect(contentRect(), 8, 8);
  QFont f(m_font);
  f.setPointSizeF(m_fontSize);
  p->setFont(f);
  p->setPen(m_textColor);
  p->drawText(contentRect().adjusted(10, 10, -10, -10), Qt::TextWordWrap, m_text);
  p->restore();
}

void ScrapItem::paintSticker(QPainter* p) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  if (m_sticker.startsWith(QStringLiteral("tape"))) {
    QColor base = QColor("#e8c9b5");
    if (m_sticker == QStringLiteral("tape-dots")) base = QColor("#d6c9e0");
    else if (m_sticker == QStringLiteral("tape-grid")) base = QColor("#c9d8c0");
    QColor fill(base.red(), base.green(), base.blue(), 170);
    p->setPen(Qt::NoPen);
    p->setBrush(fill);
    p->drawRoundedRect(contentRect(), 6, 6);
    if (m_sticker == QStringLiteral("tape-stripe")) {
      p->setPen(QPen(QColor(255, 255, 255, 150), 2));
      for (qreal x = 4; x < m_natW; x += 10) p->drawLine(QPointF(x, 0), QPointF(x - 8, m_natH));
    } else if (m_sticker == QStringLiteral("tape-dots")) {
      p->setPen(Qt::NoPen);
      p->setBrush(QColor(255, 255, 255, 170));
      for (qreal x = 8; x < m_natW; x += 14)
        for (qreal y = 8; y < m_natH; y += 14) p->drawEllipse(QPointF(x, y), 2, 2);
    } else {
      p->setPen(QPen(QColor(255, 255, 255, 130), 1));
      p->drawLine(QPointF(0, m_natH / 2), QPointF(m_natW, m_natH / 2));
      p->drawLine(QPointF(m_natW / 2, 0), QPointF(m_natW / 2, m_natH));
    }
    p->restore();
    return;
  }
  const QColor c = stickerColor(m_sticker);
  const QColor light(c.red(), c.green(), c.blue(), 70);
  p->setPen(QPen(c, 1.2));
  p->setBrush(light);
  p->drawEllipse(contentRect().adjusted(4, 4, -4, -4));
  QFont f(QStringLiteral("Segoe UI Symbol"));
  f.setPointSize(26);
  p->setFont(f);
  p->setPen(c);
  p->drawText(contentRect(), Qt::AlignCenter, stickerSymbol(m_sticker));
  p->restore();
}

void ScrapItem::paintImage(QPainter* p) {
  p->save();
  p->setRenderHint(QPainter::Antialiasing);
  if (m_frame == QStringLiteral("POLAROID")) {
    p->setPen(QPen(QColor("#e0d8cc"), 1));
    p->setBrush(Qt::white);
    p->drawRoundedRect(contentRect(), 6, 6);
    p->drawPixmap(QRectF(14, 12, m_pixmap.width(), m_pixmap.height()).toRect(), m_pixmap);
  } else if (m_frame == QStringLiteral("ROUNDED")) {
    QPainterPath path;
    path.addRoundedRect(contentRect(), 12, 12);
    p->setClipPath(path);
    p->drawPixmap(contentRect().toRect(), m_pixmap);
  } else if (m_frame == QStringLiteral("TAPE")) {
    p->drawPixmap(QRectF(8, 8, m_pixmap.width(), m_pixmap.height()).toRect(), m_pixmap);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(230, 210, 190, 150));
    p->drawRoundedRect(QRectF(0, 2, 44, 16), 3, 3);
    p->drawRoundedRect(QRectF(m_natW - 44, 2, 44, 16), 3, 3);
  } else {
    p->drawPixmap(contentRect().toRect(), m_pixmap);
  }
  p->restore();
}

void ScrapItem::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) {
  switch (m_kind) {
    case Text: paintText(p); break;
    case Sticker: paintSticker(p); break;
    case Image: paintImage(p); break;
  }
  drawHandles(p);
}

void ScrapItem::drawHandles(QPainter* p) {
  if (!isSelected()) return;
  const QColor c = Theme::current().accent;
  const qreal hs = 7;
  const QPointF corners[4] = {{0, 0}, {m_natW, 0}, {0, m_natH}, {m_natW, m_natH}};
  p->setPen(QPen(c, 1.5));
  p->setBrush(Qt::white);
  for (const QPointF& pt : corners) p->drawRect(QRectF(pt.x() - hs / 2, pt.y() - hs / 2, hs, hs));
  const QPointF rt(m_natW / 2, -14);
  p->drawLine(QPointF(m_natW / 2, 0), rt);
  p->setBrush(c);
  p->drawEllipse(rt, 4.5, 4.5);
}

int ScrapItem::handleAt(const QPointF& pos) const {
  const QPointF corners[4] = {{0, 0}, {m_natW, 0}, {0, m_natH}, {m_natW, m_natH}};
  for (int i = 0; i < 4; ++i)
    if (QLineF(pos, corners[i]).length() < 10) return i;
  if (QLineF(pos, QPointF(m_natW / 2, -14)).length() < 10) return 4;
  return -1;
}

void ScrapItem::mousePressEvent(QGraphicsSceneMouseEvent* e) {
  if (e->button() == Qt::LeftButton) {
    const int h = handleAt(e->pos());
    if (h >= 0) {
      setSelected(true);
      m_drag = (h == 4) ? Rotate : Scale;
      m_pressPos = e->scenePos();
      m_pivot = mapToScene(center());
      m_startScale = scale();
      m_startRotation = rotation();
      e->accept();
      return;
    }
  }
  QGraphicsItem::mousePressEvent(e);
}

void ScrapItem::mouseMoveEvent(QGraphicsSceneMouseEvent* e) {
  if (m_drag == Rotate) {
    const QPointF start = m_pressPos - m_pivot;
    const QPointF current = e->scenePos() - m_pivot;
    const qreal a0 = std::atan2(start.y(), start.x());
    const qreal a1 = std::atan2(current.y(), current.x());
    setRotation(m_startRotation + (a1 - a0) * 180.0 / kPi);
    e->accept();
    return;
  }
  if (m_drag == Scale) {
    const qreal d0 = QLineF(m_pivot, m_pressPos).length();
    const qreal d1 = QLineF(m_pivot, e->scenePos()).length();
    if (d0 > 0.0001) setItemScale(m_startScale * (d1 / d0));
    e->accept();
    return;
  }
  QGraphicsItem::mouseMoveEvent(e);
}

void ScrapItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* e) {
  m_drag = None;
  QGraphicsItem::mouseReleaseEvent(e);
}

QJsonObject ScrapItem::toJson() const {
  QJsonObject o;
  o["type"] = m_kind == Text ? "text" : (m_kind == Sticker ? "sticker" : "image");
  o["x"] = pos().x();
  o["y"] = pos().y();
  o["scale"] = scale();
  o["rotation"] = rotation();
  o["z"] = zValue();
  if (m_kind == Text) {
    o["text"] = m_text;
    o["font"] = m_font;
    o["fontSize"] = m_fontSize;
    o["color"] = m_textColor.name();
    o["bg"] = m_fillColor.name();
  } else if (m_kind == Sticker) {
    o["kind"] = m_sticker;
  } else {
    o["frame"] = m_frame;
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    m_pixmap.save(&buf, "PNG");
    o["base64"] = QString::fromLatin1(bytes.toBase64());
  }
  return o;
}

ScrapItem* ScrapItem::fromJson(const QJsonObject& o) {
  const QString t = o["type"].toString();
  ScrapItem* it = nullptr;
  if (t == QStringLiteral("text")) {
    it = new ScrapItem(Text);
    it->m_font = o["font"].toString(QStringLiteral("SimSun"));
    it->m_fontSize = o["fontSize"].toDouble(14.0);
    it->m_textColor = QColor(o["color"].toString(QStringLiteral("#3e3029")));
    it->m_fillColor = QColor(o["bg"].toString(QStringLiteral("#fff8ec")));
    it->setText(o["text"].toString());
  } else if (t == QStringLiteral("sticker")) {
    it = new ScrapItem(Sticker);
    it->setSticker(o["kind"].toString());
  } else {
    it = new ScrapItem(Image);
    const QByteArray bytes = QByteArray::fromBase64(o["base64"].toString().toLatin1());
    QPixmap pm;
    pm.loadFromData(bytes, "PNG");
    it->setPixmap(pm, o["frame"].toString(QStringLiteral("NONE")));
  }
  if (it) {
    it->setPos(o["x"].toDouble(), o["y"].toDouble());
    it->setItemScale(o["scale"].toDouble(1.0));
    it->setItemRotation(o["rotation"].toDouble());
    it->setZValue(o["z"].toDouble());
  }
  return it;
}

// ---------------------------------------------------------------------------
// ScrapbookView
// ---------------------------------------------------------------------------

ScrapbookView::ScrapbookView(QWidget* parent) : QGraphicsView(parent) {
  setObjectName(QStringLiteral("scrapCanvas"));
  setAccessibleName(QStringLiteral("手账画布"));
  m_scene = new QGraphicsScene(this);
  m_scene->setSceneRect(0, 0, 1200, 800);
  setScene(m_scene);
  setSceneRect(m_scene->sceneRect().adjusted(-28, -28, 28, 28));
  setRenderHint(QPainter::Antialiasing);
  setDragMode(QGraphicsView::RubberBandDrag);
  setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
  setAlignment(Qt::AlignCenter);
  m_history.setUndoLimit(100);
  setFitPage(true);
}

ScrapbookView::ItemTransform::ItemTransform(QGraphicsItem* current)
  : item(current), pos(current->pos()), scale(current->scale()), rotation(current->rotation()) {}

void ScrapbookView::ItemTransform::apply() const {
  item->setPos(pos);
  item->setScale(scale);
  item->setRotation(rotation);
}

void ScrapbookView::setFitPage(bool fit) {
  m_fitPage = fit;
  setHorizontalScrollBarPolicy(fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
  setVerticalScrollBarPolicy(fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
  if (fit) fitInView(sceneRect(), Qt::KeepAspectRatio);
  else resetTransform();
  centerOn(m_scene->sceneRect().center());
}

void ScrapbookView::resizeEvent(QResizeEvent* event) {
  QGraphicsView::resizeEvent(event);
  if (m_fitPage) fitInView(sceneRect(), Qt::KeepAspectRatio);
}

void ScrapbookView::drawPaper(QPainter* p, const QRectF& r) const {
  QColor base = QColor("#fffdfb");
  if (m_paper == QStringLiteral("grid")) base = QColor("#faf6ee");
  else if (m_paper == QStringLiteral("lined")) base = QColor("#fffcf7");
  else if (m_paper == QStringLiteral("star")) base = QColor("#f2f0fb");
  else if (m_paper == QStringLiteral("dots")) base = QColor("#fbf8f2");
  else if (m_paper == QStringLiteral("kraft")) base = QColor("#d9c9a8");
  else if (m_paper == QStringLiteral("music")) base = QColor("#fdfbf4");
  else if (m_paper == QStringLiteral("vintage")) base = QColor("#efe3c8");
  p->fillRect(r, base);

  if (m_paper == QStringLiteral("grid")) {
    p->setPen(QPen(QColor("#e8e0d0"), 1));
    for (qreal x = std::floor(r.left() / 24) * 24; x < r.right(); x += 24)
      p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (qreal y = std::floor(r.top() / 24) * 24; y < r.bottom(); y += 24)
      p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
  } else if (m_paper == QStringLiteral("lined")) {
    p->setPen(QPen(QColor("#e9dfd2"), 1));
    for (qreal y = std::floor(r.top() / 30) * 30; y < r.bottom(); y += 30)
      p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p->setPen(QPen(QColor("#d98a5f"), 1));
    p->drawLine(QPointF(40, r.top()), QPointF(40, r.bottom()));
  } else if (m_paper == QStringLiteral("star")) {
    p->setPen(QPen(QColor("#c9c2e8"), 1));
    p->setBrush(QColor("#c9c2e8"));
    for (qreal x = std::floor(r.left() / 40) * 40; x < r.right(); x += 40)
      for (qreal y = std::floor(r.top() / 40) * 40; y < r.bottom(); y += 40)
        if (int(x + y) % 3 == 0) p->drawEllipse(QPointF(x, y), 1.4, 1.4);
  } else if (m_paper == QStringLiteral("dots")) {
    p->setPen(Qt::NoPen);
    p->setBrush(QColor("#cdbfa0"));
    for (qreal x = std::floor(r.left() / 26) * 26 + 13; x < r.right(); x += 26)
      for (qreal y = std::floor(r.top() / 26) * 26 + 13; y < r.bottom(); y += 26)
        p->drawEllipse(QPointF(x, y), 1.6, 1.6);
  } else if (m_paper == QStringLiteral("kraft")) {
    p->setPen(QPen(QColor(150, 130, 95, 60), 1));
    for (int i = 0; i < int(r.width() / 18); ++i) {
      const qreal x = r.left() + i * 18 + 6;
      p->drawLine(QPointF(x, r.top()), QPointF(x + 4, r.bottom()));
    }
  } else if (m_paper == QStringLiteral("music")) {
    p->setPen(QPen(QColor("#c8b98a"), 1));
    for (qreal y0 = std::floor(r.top() / 70) * 70 + 20; y0 < r.bottom(); y0 += 70)
      for (int i = 0; i < 5; ++i)
        p->drawLine(QPointF(r.left(), y0 + i * 9), QPointF(r.right(), y0 + i * 9));
  } else if (m_paper == QStringLiteral("vintage")) {
    QRadialGradient g(r.center(), qMax(r.width(), r.height()) * 0.7);
    g.setColorAt(0, QColor(255, 250, 230, 0));
    g.setColorAt(1, QColor(120, 95, 60, 90));
    p->setPen(Qt::NoPen);
    p->setBrush(g);
    p->drawRect(r);
    p->setBrush(QColor(160, 120, 70, 40));
    p->drawEllipse(QPointF(r.left() + r.width() * 0.2, r.top() + r.height() * 0.3), 24, 18);
    p->drawEllipse(QPointF(r.left() + r.width() * 0.75, r.top() + r.height() * 0.7), 18, 14);
  }
}

void ScrapbookView::drawBackground(QPainter* p, const QRectF& r) {
  const QRectF sheet = m_scene->sceneRect();
  p->fillRect(r, Theme::current().soft);
  QColor shadow = Theme::current().ink;
  shadow.setAlpha(7);
  for (int spread = 7; spread >= 1; --spread)
    p->fillRect(sheet.translated(2, 5).adjusted(-spread, -spread, spread, spread), shadow);
  p->save();
  p->setClipRect(r.intersected(sheet));
  drawPaper(p, sheet);
  p->restore();
  p->setPen(QPen(Theme::current().line, 1));
  p->setBrush(Qt::NoBrush);
  p->drawRect(sheet);
}

QJsonArray ScrapbookView::toJson() const {
  QJsonArray arr;
  const auto items = m_scene->items();
  for (QGraphicsItem* gi : items) {
    if (auto* it = qgraphicsitem_cast<ScrapItem*>(gi)) arr.append(it->toJson());
    else if (auto* st = qgraphicsitem_cast<PenStrokeItem*>(gi)) arr.append(st->toJson());
  }
  return arr;
}

void ScrapbookView::fromJson(const QJsonArray& arr) {
  clearCanvas();
  // Persisted arrays are top-first. Reinsert from the bottom to retain ties in z-order.
  for (qsizetype i = arr.size(); i > 0; --i) {
    const QJsonValue v = arr.at(i - 1);
    if (v.isObject()) {
      const QJsonObject o = v.toObject();
      const QString t = o["type"].toString();
      if (t == QStringLiteral("stroke")) {
        if (auto* it = PenStrokeItem::fromJson(o)) m_scene->addItem(it);
      } else {
        if (auto* it = ScrapItem::fromJson(o)) m_scene->addItem(it);
      }
    }
  }
}

void ScrapbookView::clearCanvas() {
  m_dragStart.clear();
  m_currentStroke = nullptr;
  m_history.clear();
  m_scene->clear();
}

QPointF ScrapbookView::spawnPos() {
  QPointF c = mapToScene(viewport()->rect().center());
  const int i = m_spawn++ % 6;
  return c + QPointF((i % 3) * 36 - 40, (i / 3) * 40 - 40);
}

void ScrapbookView::addTextNote(const QString& text) {
  auto* it = new ScrapItem(ScrapItem::Text);
  it->setText(text.isEmpty() ? QStringLiteral("便签") : text);
  insertItem(it, QStringLiteral("添加便签"));
}

void ScrapbookView::addSticker(const QString& kindName) {
  auto* it = new ScrapItem(ScrapItem::Sticker);
  it->setSticker(kindName);
  insertItem(it, QStringLiteral("添加贴纸"));
}

void ScrapbookView::addImage(const QString& path, const QString& frame) {
  QImageReader reader(path);
  QImage img = reader.read();
  if (img.isNull()) return;
  if (img.width() > 1200 || img.height() > 1200)
    img = img.scaled(1200, 1200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  auto* it = new ScrapItem(ScrapItem::Image);
  it->setPixmap(QPixmap::fromImage(img), frame);
  insertItem(it, QStringLiteral("添加图片"));
}

void ScrapbookView::insertItem(ScrapItem* item, const QString& label) {
  item->setPos(spawnPos());
  item->setZValue(qreal(m_scene->items().size()) + 1);
  m_history.push(new MembershipCommand(*m_scene, {item}, true, label));
  animateIn(item);
}

bool ScrapbookView::exportPng(const QString& path) {
  QRectF r = m_scene->itemsBoundingRect();
  if (r.isEmpty()) r = QRectF(0, 0, 800, 600);
  const qreal pad = 24;
  r = r.adjusted(-pad, -pad, pad, pad);
  QImage img(qCeil(r.width()), qCeil(r.height()), QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::transparent);
  QPainter p(&img);
  p.setRenderHint(QPainter::Antialiasing);
  drawPaper(&p, QRectF(0, 0, img.width(), img.height()));
  m_scene->render(&p, QRectF(0, 0, img.width(), img.height()), r);
  p.end();
  return img.save(path);
}

ScrapItem* ScrapbookView::selectedScrapItem() const {
  const auto sel = m_scene->selectedItems();
  if (sel.isEmpty()) return nullptr;
  return qgraphicsitem_cast<ScrapItem*>(sel.first());
}

void ScrapbookView::scaleSelected(qreal factor) {
  if (auto* item = selectedScrapItem()) {
    recordEdit(m_history, QStringLiteral("缩放"), item->scale(),
      qBound(0.1, item->scale() * factor, 8.0), [item](qreal scale) { item->setItemScale(scale); });
  }
}

void ScrapbookView::rotateSelected(qreal degrees) {
  if (auto* item = selectedScrapItem()) {
    recordEdit(m_history, QStringLiteral("旋转"), item->rotation(),
      item->rotation() + degrees, [item](qreal rotation) { item->setItemRotation(rotation); });
  }
}

void ScrapbookView::setSelectedLayer(qreal layer) {
  if (auto* item = selectedScrapItem()) {
    recordEdit(m_history, QStringLiteral("调整图层"), item->zValue(), layer,
      [item](qreal z) { item->setZValue(z); });
  }
}

void ScrapbookView::raiseSelected() {
  if (auto* item = selectedScrapItem()) setSelectedLayer(item->zValue() + 1);
}

void ScrapbookView::lowerSelected() {
  if (auto* item = selectedScrapItem()) setSelectedLayer(item->zValue() - 1);
}

void ScrapbookView::toTop() {
  if (!selectedScrapItem()) return;
  qreal mz = 0;
  for (QGraphicsItem* gi : m_scene->items())
    if (auto* s = qgraphicsitem_cast<ScrapItem*>(gi)) mz = qMax(mz, s->zValue());
  setSelectedLayer(mz + 1);
}

void ScrapbookView::toBottom() {
  if (!selectedScrapItem()) return;
  qreal mz = 0;
  for (QGraphicsItem* gi : m_scene->items())
    if (auto* s = qgraphicsitem_cast<ScrapItem*>(gi)) mz = qMin(mz, s->zValue());
  setSelectedLayer(mz - 1);
}

void ScrapbookView::deleteSelected() {
  finishDrag();
  const auto sel = m_scene->selectedItems();
  if (!sel.isEmpty()) m_history.push(new MembershipCommand(*m_scene, sel, false, QStringLiteral("删除选中元素")));
}

void ScrapbookView::setSelectedTextColor(const QColor& color) {
  if (auto* item = selectedScrapItem(); item && item->kind() == ScrapItem::Text) {
    recordEdit(m_history, QStringLiteral("修改文字颜色"), item->textColor(), color,
      [item](const QColor& value) { item->setTextColor(value); });
  }
}

void ScrapbookView::setSelectedFillColor(const QColor& color) {
  if (auto* item = selectedScrapItem(); item && item->kind() == ScrapItem::Text) {
    recordEdit(m_history, QStringLiteral("修改便签底色"), item->fillColor(), color,
      [item](const QColor& value) { item->setFillColor(value); });
  }
}

void ScrapbookView::undo() {
  if (!m_currentStroke && m_dragStart.isEmpty()) m_history.undo();
}

void ScrapbookView::redo() {
  if (!m_currentStroke && m_dragStart.isEmpty()) m_history.redo();
}

void ScrapbookView::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
    deleteSelected();
    return;
  }
  QGraphicsView::keyPressEvent(e);
}

void ScrapbookView::wheelEvent(QWheelEvent* e) {
  if (m_dragStart.isEmpty() && selectedScrapItem() && e->angleDelta().y() != 0) {
    scaleSelected(e->angleDelta().y() > 0 ? 1.1 : 1 / 1.1);
    e->accept();
    return;
  }
  QGraphicsView::wheelEvent(e);
}

void ScrapbookView::setTool(ToolMode t) {
  finishStroke();
  finishDrag();
  m_tool = t;
  setDragMode(t == SelectTool ? RubberBandDrag : NoDrag);
  if (t != SelectTool) m_scene->clearSelection();
  viewport()->setCursor(t == PenTool ? Qt::CrossCursor
                       : (t == EraserTool ? Qt::PointingHandCursor : Qt::ArrowCursor));
}

void ScrapbookView::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) { QGraphicsView::mousePressEvent(e); return; }
  finishStroke();
  finishDrag();
  if (m_tool == PenTool) {
    m_currentStroke = new PenStrokeItem;
    m_currentStroke->setColor(m_penColor);
    m_currentStroke->setWidth(m_penWidth);
    m_currentStroke->setZValue(qreal(m_scene->items().size()) + 1);
    m_scene->addItem(m_currentStroke);
    m_currentStroke->appendPoint(mapToScene(e->pos()));
    e->accept();
    return;
  }
  if (m_tool == EraserTool) {
    const QPointF sp = mapToScene(e->pos());
    const auto hit = m_scene->items(sp);
    for (QGraphicsItem* gi : hit) {
      if (qgraphicsitem_cast<ScrapItem*>(gi) || qgraphicsitem_cast<PenStrokeItem*>(gi)) {
        m_history.push(new MembershipCommand(*m_scene, {gi}, false, QStringLiteral("擦除元素")));
        break;
      }
    }
    e->accept();
    return;
  }
  QGraphicsView::mousePressEvent(e);
  if (auto* grabbed = m_scene->mouseGrabberItem()) {
    const auto items = grabbed->isSelected() ? m_scene->selectedItems() : QList<QGraphicsItem*>{grabbed};
    for (auto* item : items) m_dragStart.append(ItemTransform(item));
  }
}

void ScrapbookView::mouseMoveEvent(QMouseEvent* e) {
  if (m_tool == PenTool && m_currentStroke) {
    m_currentStroke->appendPoint(mapToScene(e->pos()));
    e->accept();
    return;
  }
  QGraphicsView::mouseMoveEvent(e);
}

void ScrapbookView::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() == Qt::LeftButton && m_currentStroke) {
    finishStroke();
    e->accept();
    return;
  }
  QGraphicsView::mouseReleaseEvent(e);
  if (e->button() == Qt::LeftButton) finishDrag();
}

void ScrapbookView::mouseDoubleClickEvent(QMouseEvent* e) {
  auto* item = qgraphicsitem_cast<ScrapItem*>(itemAt(e->pos()));
  if (m_tool == SelectTool && e->button() == Qt::LeftButton && item && item->kind() == ScrapItem::Text) {
    finishDrag();
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(this, QStringLiteral("编辑便签文字"),
      QStringLiteral("输入文字内容"), item->text(), &ok);
    if (ok) recordEdit(m_history, QStringLiteral("编辑便签"), item->text(), text,
      [item](const QString& value) { item->setText(value); });
    e->accept();
    return;
  }
  QGraphicsView::mouseDoubleClickEvent(e);
}

void ScrapbookView::finishStroke() {
  if (auto* stroke = std::exchange(m_currentStroke, nullptr)) {
    m_scene->removeItem(stroke);
    m_history.push(new MembershipCommand(*m_scene, {stroke}, true, QStringLiteral("绘制笔迹")));
  }
}

void ScrapbookView::finishDrag() {
  if (m_dragStart.isEmpty()) return;
  auto before = std::exchange(m_dragStart, {});
  QList<ItemTransform> after;
  for (const auto& state : before) after.append(ItemTransform(state.item));
  recordEdit(m_history, QStringLiteral("调整画布元素"), before, after, [](const QList<ItemTransform>& states) {
    for (const auto& state : states) state.apply();
  });
}

void ScrapbookView::animateIn(ScrapItem* item) {
  if (!Theme::motionEnabled()) return;
  item->setOpacity(0.65);
  auto* anim = new QPropertyAnimation(item, "opacity", item);
  anim->setEndValue(1.0);
  anim->setDuration(170);
  anim->setEasingCurve(QEasingCurve::OutCubic);
  anim->start(QVariantAnimation::DeleteWhenStopped);
}
