#pragma once
#include <QColor>
#include <QGraphicsObject>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>
#include <QUndoStack>

// 画布上的单个元素：文字便签 / 内置贴纸胶带 / 本地图片
class ScrapItem : public QGraphicsObject {
public:
  enum Kind { Text, Sticker, Image };
  enum { Type = QGraphicsItem::UserType + 1 };

  explicit ScrapItem(Kind kind);

  int type() const override { return Type; }
  QRectF boundingRect() const override;
  void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override;

  Kind kind() const { return m_kind; }

  void setText(const QString& text);
  void setFontFamily(const QString& f) { m_font = f; }
  void setTextColor(const QColor& c) { m_textColor = c; update(); }
  void setFillColor(const QColor& c) { m_fillColor = c; update(); }
  QString text() const { return m_text; }
  QColor textColor() const { return m_textColor; }
  QColor fillColor() const { return m_fillColor; }

  void setSticker(const QString& kindName);
  QString sticker() const { return m_sticker; }

  void setPixmap(const QPixmap& pm, const QString& frame);
  QString frame() const { return m_frame; }

  void setItemScale(qreal s) { setScale(qBound(0.1, s, 8.0)); }
  void setItemRotation(qreal r) { setRotation(r); }

  QJsonObject toJson() const;
  static ScrapItem* fromJson(const QJsonObject& o);

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent*) override;
  void mouseMoveEvent(QGraphicsSceneMouseEvent*) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent*) override;

private:
  enum Drag { None, Move, Scale, Rotate };
  Kind m_kind;
  QString m_text;
  QString m_font = "SimSun";
  qreal m_fontSize = 14.0;
  QColor m_textColor;
  QColor m_fillColor;
  QString m_sticker;
  QPixmap m_pixmap;
  QString m_frame;
  qreal m_natW = 120.0;
  qreal m_natH = 120.0;
  const qreal m_margin = 18.0;

  Drag m_drag = None;
  QPointF m_pressPos;
  QPointF m_pivot;
  qreal m_startScale = 1.0;
  qreal m_startRotation = 0.0;

  QRectF contentRect() const { return QRectF(0, 0, m_natW, m_natH); }
  QPointF center() const { return QPointF(m_natW / 2, m_natH / 2); }
  void recalc() { setTransformOriginPoint(center()); }
  int handleAt(const QPointF& pos) const;
  void drawHandles(QPainter* p);
  void paintText(QPainter* p);
  void paintSticker(QPainter* p);
  void paintImage(QPainter* p);
};

class QGraphicsScene;
class PenStrokeItem;

class ScrapbookView : public QGraphicsView {
  Q_OBJECT
public:
  enum ToolMode { SelectTool, PenTool, EraserTool };

  explicit ScrapbookView(QWidget* parent = nullptr);

  QJsonArray toJson() const;
  void fromJson(const QJsonArray& arr);
  void clearCanvas();
  const QUndoStack& history() const { return m_history; }

  void addTextNote(const QString& text = QString());
  void addSticker(const QString& kindName);
  void addImage(const QString& path, const QString& frame);
  bool exportPng(const QString& path);
  void setFitPage(bool fit);

  void setPaper(const QString& paper) { m_paper = paper; viewport()->update(); }
  QString paper() const { return m_paper; }

  void setTool(ToolMode t);
  ToolMode tool() const { return m_tool; }
  void setPenColor(const QColor& c) { m_penColor = c; }
  QColor penColor() const { return m_penColor; }
  void setPenWidth(qreal w) { m_penWidth = w; }
  qreal penWidth() const { return m_penWidth; }

  ScrapItem* selectedScrapItem() const;

public slots:
  void undo();
  void redo();
  void scaleSelected(qreal factor);
  void rotateSelected(qreal degrees);
  void raiseSelected();
  void lowerSelected();
  void toTop();
  void toBottom();
  void deleteSelected();
  void setSelectedTextColor(const QColor& color);
  void setSelectedFillColor(const QColor& color);

protected:
  void drawBackground(QPainter*, const QRectF&) override;
  void resizeEvent(QResizeEvent*) override;
  void keyPressEvent(QKeyEvent*) override;
  void wheelEvent(QWheelEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  void mouseDoubleClickEvent(QMouseEvent*) override;

private:
  QGraphicsScene* m_scene;
  QString m_paper = "cream";
  int m_spawn = 0;
  bool m_fitPage = true;
  QPointF spawnPos();
  void drawPaper(QPainter*, const QRectF&) const;
  void animateIn(ScrapItem* item);
  void insertItem(ScrapItem* item, const QString& label);
  void finishStroke();
  void finishDrag();
  void setSelectedLayer(qreal layer);

  struct ItemTransform {
    explicit ItemTransform(QGraphicsItem* item);
    void apply() const;
    bool operator==(const ItemTransform&) const = default;
    QGraphicsItem* item;
    QPointF pos;
    qreal scale;
    qreal rotation;
  };
  QList<ItemTransform> m_dragStart;
  QUndoStack m_history;

  ToolMode m_tool = SelectTool;
  QColor m_penColor{QColor("#4A2E1B")};
  qreal m_penWidth = 3.0;
  PenStrokeItem* m_currentStroke = nullptr;
};
