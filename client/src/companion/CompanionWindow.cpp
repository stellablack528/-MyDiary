#include "CompanionWindow.h"

#include "../Theme.h"
#include "../database/Database.h"

#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDialog>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>
#include <QWindow>

namespace {
// The existing winter banner supplies the cookie texture and icing.
QPainterPath cookieOutline() {
  QPainterPath path;
  path.moveTo(718, 295);
  path.cubicTo(683, 244, 719, 177, 781, 176);
  path.cubicTo(843, 172, 884, 219, 868, 285);
  path.cubicTo(878, 287, 887, 299, 892, 314);
  path.cubicTo(927, 315, 953, 330, 953, 352);
  path.cubicTo(957, 381, 937, 395, 908, 398);
  path.cubicTo(914, 412, 918, 424, 910, 431);
  path.lineTo(895, 442);
  path.lineTo(881, 444);
  path.cubicTo(886, 477, 911, 493, 911, 530);
  path.cubicTo(913, 555, 887, 569, 862, 566);
  path.cubicTo(817, 565, 807, 543, 789, 504);
  path.cubicTo(778, 470, 774, 507, 761, 533);
  path.cubicTo(750, 558, 723, 569, 697, 561);
  path.cubicTo(667, 555, 668, 526, 677, 500);
  path.cubicTo(688, 468, 704, 443, 707, 410);
  path.cubicTo(705, 393, 687, 398, 665, 388);
  path.cubicTo(639, 380, 625, 373, 630, 347);
  path.cubicTo(635, 322, 673, 315, 705, 314);
  path.cubicTo(707, 305, 712, 299, 718, 295);
  path.closeSubpath();
  return path;
}

void drawCocoa(QPainter& painter) {
  painter.save();
  painter.translate(112, 92);
  painter.setPen(QPen(QColor("#a36750"), 2.5, Qt::SolidLine, Qt::RoundCap));
  painter.setBrush(Qt::NoBrush);
  painter.drawEllipse(QRectF(28, 7, 13, 14));
  QPainterPath cup;
  cup.moveTo(0, 4);
  cup.cubicTo(1, 2, 31, 2, 32, 4);
  cup.lineTo(29, 22);
  cup.cubicTo(28, 29, 6, 29, 4, 22);
  cup.closeSubpath();
  painter.setBrush(QColor("#f9e9d6"));
  painter.drawPath(cup);
  painter.setBrush(QColor("#714735"));
  painter.drawEllipse(QRectF(1, 0, 30, 8));
  painter.setPen(QPen(QColor("#f4d6b4"), 1.7, Qt::SolidLine, Qt::RoundCap));
  painter.drawLine(QPointF(12, 3.5), QPointF(18, 3.5));
  QPainterPath steam;
  steam.moveTo(14, -5);
  steam.cubicTo(7, -10, 20, -13, 14, -20);
  steam.moveTo(23, -6);
  steam.cubicTo(18, -10, 27, -13, 25, -17);
  painter.setPen(QPen(QColor("#e9cfb4"), 2.5, Qt::SolidLine, Qt::RoundCap));
  painter.drawPath(steam);
  painter.restore();
}
}

CompanionWindow::CompanionWindow()
  : m_art(QStringLiteral(":/diary/gingerbread.jpg")), m_cookie(cookieOutline()) {
  setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
  setAttribute(Qt::WA_TranslucentBackground);
  // The companion is the only visible window while it is active.
  setAttribute(Qt::WA_QuitOnClose, false);
  setObjectName(QStringLiteral("gingerbreadCompanion"));
  setWindowTitle(QStringLiteral("姜饼人桌面挂件"));
  setAccessibleName(windowTitle());
  setAccessibleDescription(QStringLiteral("点击随手记。右键打开专注计时菜单。按 Escape 返回主窗口。"));
  setToolTip(accessibleDescription());
  setFocusPolicy(Qt::StrongFocus);
  setCursor(Qt::PointingHandCursor);
  setFixedSize(166, 162);
  m_clock.setInterval(200);
  connect(&m_clock, &QTimer::timeout, this, &CompanionWindow::updateClock);
  connect(this, &CompanionWindow::clicked, this, &CompanionWindow::recordMood);
}

void CompanionWindow::showOn(QScreen* screen) {
  // Create the native handle before selecting the screen for a top-level window.
  winId();
  if (screen && windowHandle()) windowHandle()->setScreen(screen);
  if (const auto* monitor = screen ? screen : QGuiApplication::primaryScreen()) {
    const auto work = monitor->availableGeometry();
    move(qMax(work.left(), work.right() - width() - 13), qMax(work.top(), work.bottom() - height() - 13));
  }
  show();
}

void CompanionWindow::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(46, 30, 20, 45));
  p.drawEllipse(QRectF(36, 120, 94, 13));

  if (!m_art.isNull()) {
    p.save();
    p.translate(29, 5);
    p.scale(0.32, 0.32);
    p.translate(-625, -171);
    if (hasFocus()) {
      p.setPen(QPen(QColor("#e6c4a0"), 8));
      p.setBrush(Qt::NoBrush);
      p.drawPath(m_cookie);
    }
    p.setClipPath(m_cookie);
    p.drawPixmap(0, 0, m_art);
    p.restore();
  } else {
    p.setPen(QColor("#743d28"));
    p.setFont(Theme::serif(30));
    p.drawText(QRectF(24, 15, 118, 110), Qt::AlignCenter, QStringLiteral("姜饼"));
  }

  QString detail;
  if (m_clock.isActive()) {
    const auto seconds = qMax<qint64>(0, (m_deadline.remainingTime() + 999) / 1000);
    detail = QStringLiteral("%1:%2").arg(seconds / 60, 2, 10, QLatin1Char('0'))
                                    .arg(seconds % 60, 2, 10, QLatin1Char('0'));
  } else if (m_cocoaReady) {
    drawCocoa(p);
    detail = QStringLiteral("热可可好了");
  }
  if (!detail.isEmpty()) {
    const QRectF label(36, 135, 94, 23);
    p.setBrush(QColor("#fff1df"));
    p.setPen(QColor("#e1b99a"));
    p.drawRoundedRect(label, 11, 11);
    p.setPen(QColor("#5d382c"));
    auto labelFont = font();
    labelFont.setPixelSize(13);
    labelFont.setBold(true);
    p.setFont(labelFont);
    p.drawText(label, Qt::AlignCenter, detail);
  }
}

void CompanionWindow::contextMenuEvent(QContextMenuEvent* event) {
  QMenu menu(this);
  menu.addAction(QStringLiteral("随手记一句"), this, &CompanionWindow::recordMood);
  auto* focus = menu.addMenu(QStringLiteral("开始专注"));
  for (const int minutes : {15, 25, 45}) {
    focus->addAction(QStringLiteral("%1 分钟").arg(minutes), this, [this, minutes] {
      if (m_clock.isActive() &&
          QMessageBox::question(this, QStringLiteral("重新计时"), QStringLiteral("用新的计时替换当前专注？"),
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
      startFocus(minutes * 60 * 1000);
    });
  }
  if (m_clock.isActive()) menu.addAction(QStringLiteral("取消计时"), this, &CompanionWindow::resetFocus);
  if (m_cocoaReady) menu.addAction(QStringLiteral("收下热可可"), this, &CompanionWindow::resetFocus);
  menu.addSeparator();
  menu.addAction(QStringLiteral("返回主窗口"), this, &CompanionWindow::restoreRequested);
  menu.exec(event->globalPos());
}

void CompanionWindow::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Escape) {
    emit restoreRequested();
  } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
    click();
  } else {
    QAbstractButton::keyPressEvent(event);
  }
}

void CompanionWindow::closeEvent(QCloseEvent* event) {
  event->ignore();
  emit restoreRequested();
}

void CompanionWindow::recordMood() {
  QDialog dialog(this);
  dialog.setWindowTitle(QStringLiteral("随手记一句"));
  dialog.setMinimumWidth(288);
  auto* column = new QVBoxLayout(&dialog);
  auto* field = new QLineEdit;
  field->setObjectName(QStringLiteral("companionMoodText"));
  field->setPlaceholderText(QStringLiteral("此刻想留下一句话…"));
  field->setAccessibleName(QStringLiteral("此刻心情"));
  field->setMaxLength(160);
  field->setText(m_moodDraft);
  column->addWidget(field);
  auto* error = new QLabel;
  error->setObjectName(QStringLiteral("formError"));
  error->setWordWrap(true);
  error->hide();
  column->addWidget(error);
  auto* actions = new QHBoxLayout;
  actions->addStretch();
  auto* cancel = new QPushButton(QStringLiteral("返回"));
  auto* save = new QPushButton(QStringLiteral("存入日记"));
  save->setObjectName(QStringLiteral("companionSaveMood"));
  save->setProperty("role", "primary");
  save->setEnabled(!m_moodDraft.trimmed().isEmpty());
  save->setDefault(true);
  actions->addWidget(cancel);
  actions->addWidget(save);
  column->addLayout(actions);
  connect(field, &QLineEdit::textChanged, save, [save](const QString& input) {
    save->setEnabled(!input.trimmed().isEmpty());
  });
  connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
  connect(save, &QPushButton::clicked, &dialog, [this, &dialog, field, error] {
    auto& database = Database::instance();
    DiaryEntry entry;
    entry.date = database.today();
    entry.title = QStringLiteral("此刻心情");
    entry.body = field->text().trimmed();
    if (entry.body.isEmpty()) return;
    if (database.createEntry(entry).isEmpty()) {
      error->setText(QStringLiteral("日记暂时无法保存，刚写的内容仍在输入框里。"));
      error->show();
      return;
    }
    emit moodRecorded();
    dialog.accept();
  });
  field->setFocus();
  dialog.adjustSize();
  if (const auto* monitor = screen()) {
    const auto work = monitor->availableGeometry();
    dialog.move(qBound(work.left(), geometry().right() - dialog.width() + 1,
                        qMax(work.left(), work.right() - dialog.width() + 1)),
                qMax(work.top(), geometry().top() - dialog.height() - 8));
  }
  const int result = dialog.exec();
  m_moodDraft = result == QDialog::Accepted ? QString() : field->text();
}

void CompanionWindow::startFocus(int durationMs) {
  if (durationMs <= 0) return;
  m_cocoaReady = false;
  m_deadline = QDeadlineTimer(durationMs);
  m_clock.start();
  update();
}

void CompanionWindow::resetFocus() {
  m_clock.stop();
  m_cocoaReady = false;
  update();
}

void CompanionWindow::updateClock() {
  if (m_clock.isActive() && m_deadline.hasExpired()) {
    m_clock.stop();
    m_cocoaReady = true;
    emit focusFinished();
  }
  update();
}
