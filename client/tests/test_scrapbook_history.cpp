#include "../src/views/ScrapbookView.h"

#include <QApplication>
#include <QGraphicsScene>
#include <QMouseEvent>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool result, const char* message) {
  if (!result) {
    std::cerr << message << '\n';
    std::exit(EXIT_FAILURE);
  }
}

void mouse(QWidget* viewport, QEvent::Type type, QPoint point, Qt::MouseButton button, Qt::MouseButtons held) {
  QMouseEvent event(type, point, viewport->mapToGlobal(point), button, held, Qt::NoModifier);
  QApplication::sendEvent(viewport, &event);
}

void drag(ScrapbookView& canvas, QPointF from, QPointF to) {
  const QPoint start = canvas.mapFromScene(from);
  const QPoint end = canvas.mapFromScene(to);
  auto* viewport = canvas.viewport();
  mouse(viewport, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
  mouse(viewport, QEvent::MouseMove, (start + end) / 2, Qt::NoButton, Qt::LeftButton);
  mouse(viewport, QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
  mouse(viewport, QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
}
}

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  ScrapbookView canvas;
  canvas.resize(840, 600);
  canvas.show();
  app.processEvents();

  const QJsonArray original{
    QJsonObject{{"type", "sticker"}, {"kind", "star"}, {"x", 200}, {"y", 180}, {"z", 1}},
    QJsonObject{{"type", "sticker"}, {"kind", "flower"}, {"x", 460}, {"y", 250}, {"z", 1}},
    QJsonObject{{"type", "sticker"}, {"kind", "heart"}, {"x", 600}, {"y", 300}, {"z", 1}}
  };
  canvas.fromJson(original);
  require(canvas.history().isClean(), "loaded document has history");
  const auto initial = canvas.toJson();
  require(initial.first().toObject()["kind"] == "star", "saved stacking order changed on load");
  const auto items = canvas.scene()->items();
  auto* star = qgraphicsitem_cast<ScrapItem*>(items[0]);
  auto* flower = qgraphicsitem_cast<ScrapItem*>(items[1]);

  star->setSelected(true);
  flower->setSelected(true);
  const auto starPosition = star->pos();
  const auto flowerPosition = flower->pos();
  const QPointF start = star->mapToScene(QPointF(36, 36));
  drag(canvas, start, start + QPointF(41, 65));
  require(canvas.history().count() == 1 && star->pos() != starPosition && flower->pos() != flowerPosition,
          "a multi-item drag must produce one command");
  const auto moved = canvas.toJson();
  canvas.undo();
  require(canvas.toJson() == initial, "drag undo lost the original positions");
  canvas.redo();
  require(canvas.toJson() == moved, "drag redo lost the final positions");

  flower->setSelected(false);
  const auto corner = star->mapToScene(QPointF(72, 72));
  drag(canvas, corner, corner + QPointF(26, 26));
  require(canvas.history().count() == 2 && star->scale() > 1.2, "corner drag did not record a scale");
  const auto pivot = star->mapToScene(star->transformOriginPoint());
  const auto handle = star->mapToScene(QPointF(36, -14));
  drag(canvas, handle, pivot + QPointF(60, 0));
  require(canvas.history().count() == 3 && star->rotation() > 60, "rotation handle did not record a rotation");
  const auto transformed = canvas.toJson();
  canvas.undo();
  canvas.undo();
  require(canvas.toJson() == moved, "rotation or scale undo lost the earlier transform");
  canvas.redo();
  canvas.redo();
  require(canvas.toJson() == transformed, "rotation or scale redo lost the final transform");

  flower->setSelected(true);
  canvas.deleteSelected();
  require(canvas.history().count() == 4 && canvas.scene()->items().size() == 1, "multi-delete did not group items");
  canvas.undo();
  require(canvas.toJson() == transformed, "undo deletion lost the stacking order or the transform");
  canvas.redo();
  require(canvas.scene()->items().size() == 1, "redo deletion did not remove both items");
  canvas.undo();
  canvas.addTextNote(QStringLiteral("今天的便签"));
  require(!canvas.history().canRedo(), "a new edit must discard the redo branch");
  canvas.undo();
  require(canvas.toJson() == transformed, "undo insertion changed existing items");
  canvas.redo();
  require(canvas.scene()->items().size() == 4, "redo insertion did not restore the note");

  canvas.setTool(ScrapbookView::PenTool);
  drag(canvas, QPointF(100, 100), QPointF(170, 150));
  const auto drawn = canvas.toJson();
  require(drawn.size() == 5, "pen stroke missing");
  canvas.undo();
  require(canvas.toJson().size() == 4, "undo did not remove the stroke");
  canvas.redo();
  require(canvas.toJson() == drawn, "redo did not restore the stroke");
  canvas.setTool(ScrapbookView::EraserTool);
  drag(canvas, QPointF(120, 114), QPointF(120, 114));
  require(canvas.toJson().size() == 4, "eraser did not delete the stroke");
  canvas.undo();
  require(canvas.toJson() == drawn, "undo erase did not restore the stroke");

  canvas.fromJson(original);
  require(canvas.history().isClean() && canvas.history().count() == 0, "load reused an unrelated document's history");
  canvas.undo();
  require(canvas.toJson() == initial, "undo mutated a newly loaded document");

  for (int i = 0; i < 105; ++i) {
    canvas.addSticker(QStringLiteral("moon"));
    canvas.scene()->items().first()->setSelected(true);
    canvas.deleteSelected();
  }
  require(canvas.history().count() == 100 && canvas.toJson() == initial, "history limit broke scene ownership");
  while (canvas.history().canUndo()) canvas.undo();
  require(canvas.toJson() == initial, "undo across the limit left stray items");
  canvas.clearCanvas();
  require(canvas.scene()->items().isEmpty() && !canvas.history().canRedo(), "clear retained old items or history");
  std::cout << "PASS: grouped drag, handles, deletion, pen and eraser, branch, document load and history limit\n";
}
