#pragma once

#include <QImage>
#include <QVariantAnimation>
#include <QWidget>

class HeroBanner : public QWidget {
public:
  explicit HeroBanner(QWidget* parent = nullptr);
  void setTheme(const QString& key, bool animate);

protected:
  void paintEvent(QPaintEvent*) override;
  void resizeEvent(QResizeEvent*) override;

private:
  QImage makeLayer(const QString& key) const;
  QImage blendedLayer() const;
  QString m_key;
  QImage m_previous;
  QImage m_current;
  QVariantAnimation m_fade;
};
