#pragma once

#include <QAbstractButton>
#include <QDeadlineTimer>
#include <QPainterPath>
#include <QPixmap>
#include <QTimer>

class QScreen;

class CompanionWindow final : public QAbstractButton {
  Q_OBJECT

public:
  CompanionWindow();
  void showOn(QScreen* screen);

signals:
  void restoreRequested();
  void moodRecorded();
  void focusFinished();

protected:
  void paintEvent(QPaintEvent* event) override;
  void contextMenuEvent(QContextMenuEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void closeEvent(QCloseEvent* event) override;

private slots:
  void recordMood();
  void startFocus(int durationMs);
  void resetFocus();
  void updateClock();

private:
  QPixmap m_art;
  QPainterPath m_cookie;
  QDeadlineTimer m_deadline;
  QTimer m_clock;
  QString m_moodDraft;
  bool m_cocoaReady = false;
};
