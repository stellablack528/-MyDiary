#pragma once
#include <QString>
#include <QWidget>

class EnvelopeWidget : public QWidget {
  Q_OBJECT
public:
  explicit EnvelopeWidget(QWidget* parent = nullptr);

  void setStatus(const QString& status, int daysLeft, const QString& unlockOn);

protected:
  void paintEvent(QPaintEvent*) override;

private:
  QString m_status;
  int m_daysLeft = 0;
  QString m_unlockOn;
};
