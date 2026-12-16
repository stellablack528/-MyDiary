#include "Theme.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

const QMap<QString, QString>& moodLabels() {
  static const QMap<QString, QString> labels = {
    {"calm", QStringLiteral("平静")}, {"sad", QStringLiteral("难过")},
    {"heavy", QStringLiteral("沉重")}, {"hopeful", QStringLiteral("有期待")},
    {"healing", QStringLiteral("好一点")},
  };
  return labels;
}

QString selectedKey = QStringLiteral("botanical");

QStringList paletteColors(const Palette& p) {
  const QList<QColor> colors = {
    p.page, p.ink, p.muted, p.line, p.paper, p.accent, p.accentHover, p.soft, p.sidebar,
    p.navFill, p.navInk, p.dayFill, p.dayInk, p.writingPaper, p.envelopeFill, p.envelopeLine,
    p.stampFill, p.stampInk, p.hero, p.heroLine, p.brand, p.focus,
  };
  QStringList values;
  for (const QColor& color : colors) values.append(color.name());
  return values;
}

} // namespace

namespace Theme {

const QStringList& moodKeys() {
  static const QStringList keys = {"calm", "sad", "heavy", "hopeful", "healing"};
  return keys;
}

QString moodLabel(const QString& mood) { return moodLabels().value(mood); }

QColor moodColor(const QString& mood) {
  static const QMap<QString, QColor> colors = {
    {"calm", QColor("#759383")}, {"sad", QColor("#7c95ae")}, {"heavy", QColor("#aa87a5")},
    {"hopeful", QColor("#cf9751")}, {"healing", QColor("#c78576")},
  };
  return colors.value(mood, QColor("#a7978e"));
}

const QMap<QString, Palette>& palettes() {
  static const QMap<QString, Palette> values = {
    {"gingerbread", {
      QColor("#f9f4ec"), QColor("#49372c"), QColor("#746055"), QColor("#e8d9ca"),
      QColor("#fffdf8"), QColor("#95553c"), QColor("#793e2e"), QColor("#f2e6d8"), QColor("#f4ebe0"),
      QColor("#efdfd0"), QColor("#843d32"), QColor("#efdfd0"), QColor("#783e31"), QColor("#fbf6ee"),
      QColor("#f7ece1"), QColor("#e7d2c2"), QColor("#eedbd0"), QColor("#963f38"),
      QColor("#f7efe3"), QColor("#e9d8c5"), QColor("#efdbc9"), QColor("#ac7258"),
      QStringLiteral("冬日姜饼人"),
    }},
    {"botanical", {
      QColor("#f5f8ef"), QColor("#283f33"), QColor("#526659"), QColor("#d6e2d1"),
      QColor("#fdfef9"), QColor("#356b55"), QColor("#285943"), QColor("#e6efe1"), QColor("#e7f1e7"),
      QColor("#d9eadc"), QColor("#285943"), QColor("#e1eee1"), QColor("#285943"), QColor("#f8faef"),
      QColor("#eff3e6"), QColor("#d3e1cf"), QColor("#e7efdd"), QColor("#356b55"),
      QColor("#f5f4e6"), QColor("#dae1cd"), QColor("#d3e8d8"), QColor("#72a486"),
      QStringLiteral("青植手帖"),
    }},
    {"ocean", {
      QColor("#f1f7f9"), QColor("#243e4f"), QColor("#4d6877"), QColor("#d5e4e9"),
      QColor("#fcfeff"), QColor("#326781"), QColor("#25536b"), QColor("#e1edf3"), QColor("#e7f1f6"),
      QColor("#dcebf2"), QColor("#2a5d77"), QColor("#deedf4"), QColor("#2a5d77"), QColor("#f3f9fc"),
      QColor("#e7f1f6"), QColor("#d1e4ec"), QColor("#e2eff6"), QColor("#326781"),
      QColor("#e8f2f5"), QColor("#d3e4ea"), QColor("#d4e8f0"), QColor("#6c9eb3"),
      QStringLiteral("海屿微澜"),
    }},
  };
  return values;
}

const QStringList& themeKeys() {
  static const QStringList keys = {"botanical", "ocean", "gingerbread"};
  return keys;
}

const QString& key() { return selectedKey; }

const Palette& current() { return palettes().constFind(selectedKey).value(); }

void setCurrent(const QString& key) {
  selectedKey = palettes().contains(key) ? key : QStringLiteral("botanical");
}

QFont serif(int size) {
  QFont font;
  font.setFamilies({QStringLiteral("Noto Serif CJK SC"), QStringLiteral("SimSun"),
                    QStringLiteral("Songti SC"), QStringLiteral("Georgia")});
  font.setPixelSize(size);
  font.setBold(true);
  return font;
}

QIcon icon(Icon type, const QColor& color, int size) {
  QPixmap picture(size * 2, size * 2);
  picture.setDevicePixelRatio(2);
  picture.fill(Qt::transparent);
  QPainter p(&picture);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 24.0, size / 24.0);
  p.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  switch (type) {
    case Icon::Book:
    case Icon::Journal:
    case Icon::Scrapbook: {
      const bool brand = type == Icon::Book;
      if (brand) {
        p.translate(12, 12);
        p.rotate(-12);
        p.translate(-12, -12);
      }
      p.drawRoundedRect(QRectF(5, 3.5, 14, 17), 2.3, 2.3);
      p.drawLine(QPointF(8, 4), QPointF(8, 20));
      if (type == Icon::Scrapbook) {
        p.drawLine(QPointF(11, 15), QPointF(16, 9));
        p.drawLine(QPointF(11, 15), QPointF(14, 15));
      } else {
        p.drawLine(QPointF(11, 9), QPointF(16, 9));
        p.drawLine(QPointF(11, 13), QPointF(15, 13));
      }
      break;
    }
    case Icon::Letter:
      p.drawRoundedRect(QRectF(3.5, 6, 17, 12), 2, 2);
      p.drawPolyline(QPolygonF{QPointF(4.5, 7), QPointF(12, 13), QPointF(19.5, 7)});
      break;
    case Icon::Exchange:
      p.drawPolyline(QPolygonF{QPointF(14, 5), QPointF(19, 9), QPointF(5, 9)});
      p.drawPolyline(QPolygonF{QPointF(10, 19), QPointF(5, 15), QPointF(19, 15)});
      break;
    case Icon::Search:
      p.drawEllipse(QPointF(10, 10), 5.7, 5.7);
      p.drawLine(QPointF(14, 14), QPointF(19, 19));
      break;
    case Icon::Dot:
      p.setPen(Qt::NoPen);
      p.setBrush(color);
      p.drawEllipse(QPointF(12, 12), 6.5, 6.5);
      break;
  }
  p.end();
  return QIcon(picture);
}

bool motionEnabled() {
#ifdef Q_OS_WIN
  BOOL enabled = TRUE;
  if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0))
    return enabled != FALSE;
#endif
  return qApp->style()->styleHint(QStyle::SH_Widget_Animate) != 0;
}

QString stylesheet() {
  static const QStringList tokens = {
    "page", "ink", "muted", "line", "paper", "accent", "accentHover", "soft", "sidebar",
    "navFill", "navInk", "dayFill", "dayInk", "writingPaper", "envelopeFill", "envelopeLine",
    "stampFill", "stampInk", "hero", "heroLine", "brand", "focus",
  };
  QString qss = QStringLiteral(R"(
QMainWindow, QWidget#central, QWidget#mobileCentral { background: {{page}}; }
QFrame#mobileNavigation { background: {{sidebar}}; border-top: 1px solid {{line}}; }
QFrame#mobileNavigation QToolButton {
  background: transparent; color: {{muted}}; border: 1px solid transparent;
  border-radius: 8px; min-height: 42px; padding: 3px; font-size: 12px;
}
QFrame#mobileNavigation QToolButton:checked {
  background: {{navFill}}; color: {{navInk}}; font-weight: bold;
}
QLabel#mobilePageTitle, QLabel#mobileHeroTitle {
  font-family: "SimSun", "Noto Serif CJK SC", Georgia; font-weight: bold;
}
QLabel#mobilePageTitle { font-size: 27px; }
QLabel#mobileHeroTitle { font-size: 23px; }
QScrollArea#mobileEditorScroll, QScrollArea#mobileScrapTools { border: none; background: transparent; }
QScrollArea#mobileEditorScroll > QWidget > QWidget { background: {{paper}}; }
QWidget { color: {{ink}}; font-family: "Microsoft YaHei UI", "Segoe UI"; font-size: 13px; }
QFrame#sidebar { background: {{sidebar}}; border-right: 1px solid {{line}}; }
QLabel#brandIcon { background: {{brand}}; border-radius: 11px; }
QLabel#brand, QLabel#pageTitle, QLabel#heroTitle, QLabel#sectionTitle, QLabel#dialogTitle {
  font-family: "SimSun", "Noto Serif CJK SC", Georgia; font-weight: bold;
}
QLabel#brand { font-size: 23px; }
QLabel#brandSub { color: {{muted}}; font-family: Georgia; font-size: 11px; }
QLabel#pageTitle { font-size: 37px; }
QLabel#heroTitle { font-size: 32px; }
QLabel#sectionTitle { font-size: 21px; }
QLabel#dialogTitle { font-size: 28px; }
QLabel#eyebrow, QLabel[muted="true"] { color: {{muted}}; }
QLabel#localNote { font-size: 11px; color: {{muted}}; }
QLabel#formError { background: #f8ebe7; color: #82352c; border-radius: 7px; padding: 6px 9px; }
QFrame#statusTag { background: {{soft}}; border-radius: 8px; }
QLabel#statusTag { background: {{soft}}; color: {{navInk}}; border-radius: 8px; padding: 4px 9px; }
QPushButton, QToolButton { background: {{paper}}; color: {{ink}}; border: 1px solid {{line}}; border-radius: 8px; padding: 7px 11px; min-height: 17px; }
QPushButton:hover, QToolButton:hover, QToolButton:checked { background: {{soft}}; border-color: {{focus}}; }
QPushButton:pressed, QToolButton:pressed { background: {{navFill}}; }
QPushButton:focus, QToolButton:focus { border-color: {{accent}}; }
QPushButton:disabled, QToolButton:disabled { color: {{muted}}; }
QPushButton#navButton { text-align: left; padding: 9px 11px; border: 1px solid transparent; background: transparent; color: {{muted}}; font-size: 13px; }
QPushButton#navButton:hover { background: {{soft}}; color: {{navInk}}; }
QPushButton#navButton:checked { background: {{navFill}}; color: {{navInk}}; font-weight: bold; }
QPushButton#navButton:focus { border-color: {{focus}}; }
QPushButton[role="primary"] { background: {{accent}}; color: white; border: 1px solid {{accent}}; padding: 8px 14px; font-weight: bold; }
QPushButton[role="primary"]:hover, QPushButton[role="primary"]:pressed { background: {{accentHover}}; }
QPushButton[role="primary"]:focus { border-color: {{ink}}; }
QPushButton[role="primary"]:disabled { background: {{soft}}; color: {{muted}}; border-color: {{line}}; }
QPushButton[role="paper"] { background: {{paper}}; color: {{navInk}}; border-color: {{focus}}; padding: 8px 13px; font-weight: bold; }
QPushButton[role="paper"]:hover { background: {{soft}}; }
QPushButton[role="danger"] { color: #963f34; }
QPushButton[role="link"] { background: transparent; border: 1px solid transparent; color: {{accent}}; padding: 3px 5px; }
QPushButton[role="link"]:hover { text-decoration: underline; }
QPushButton[role="link"]:focus { border-color: {{focus}}; }
QPushButton[role="mood"] { padding: 6px 8px; }
QPushButton[role="mood"]:checked, QPushButton[role="secondary"]:checked {
  background: {{soft}}; border-color: {{focus}}; color: {{navInk}}; font-weight: bold;
}
QToolButton#moodTile { padding: 5px 4px; min-height: 40px; font-size: 12px; }
QToolButton#stickerTile { padding: 4px; min-height: 30px; }
QLineEdit, QPlainTextEdit, QTextEdit, QAbstractSpinBox, QComboBox {
  background: {{paper}}; border: 1px solid {{line}}; border-radius: 8px;
  padding: 6px 9px; min-height: 17px; selection-background-color: {{accent}}; selection-color: white;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QAbstractSpinBox:focus, QComboBox:focus { border-color: {{accent}}; }
QComboBox, QDateEdit[calendarPopup="true"] { padding-right: 25px; }
QComboBox::drop-down, QDateEdit[calendarPopup="true"]::drop-down { border: none; width: 23px; }
QComboBox::down-arrow, QDateEdit[calendarPopup="true"]::down-arrow { image: url(:/diary/chevron.png); width: 9px; height: 6px; }
QComboBox QAbstractItemView, QMenu { background: {{paper}}; border: 1px solid {{line}}; selection-background-color: {{navFill}}; selection-color: {{navInk}}; outline: 0; padding: 4px; }
QMenu::item { padding: 7px 20px 7px 12px; border-radius: 5px; }
QMenu::separator { height: 1px; background: {{line}}; margin: 4px 6px; }
QFrame[panel="true"] { background: {{paper}}; border: 1px solid {{line}}; border-radius: 12px; }
QFrame#writingPaper { background: {{writingPaper}}; border: 1px solid {{line}}; border-radius: 12px; }
QFrame#formDivider { background: {{line}}; border: none; }
QLineEdit#entryTitle { font-family: "SimSun", serif; font-weight: bold; font-size: 22px; padding: 9px 8px; }
QLineEdit#entryTitle, QPlainTextEdit#entryBody { background: transparent; border-color: transparent; }
QLineEdit#entryTitle:focus, QPlainTextEdit#entryBody:focus { border-color: {{focus}}; }
QLabel#moodEmojiLabel { font-family: "Segoe UI Emoji", "Noto Color Emoji", "Apple Color Emoji"; font-size: 16px; }
QPlainTextEdit#entryBody, QPlainTextEdit#readerBody { font-size: 15px; }
QPlainTextEdit#readerBody { background: {{writingPaper}}; padding: 13px 15px; }
QListWidget#entryList { background: transparent; border: none; outline: 0; }
QListWidget#assetGrid { background: {{writingPaper}}; border: 1px solid {{line}}; border-radius: 10px; outline: 0; }
QListWidget#assetGrid::item { background: {{paper}}; border: 1px solid {{line}}; border-radius: 8px; padding: 5px; }
QListWidget#assetGrid::item:hover, QListWidget#assetGrid::item:selected { background: {{soft}}; border-color: {{focus}}; color: {{navInk}}; }
QGraphicsView#scrapCanvas { background: {{soft}}; border: 1px solid {{line}}; border-radius: 10px; }
QTabWidget#scrapTools::pane { background: {{paper}}; border: 1px solid {{line}}; border-radius: 10px; top: -1px; }
QTabWidget#scrapTools QTabBar::tab { background: {{page}}; color: {{muted}}; min-width: 48px; padding: 8px 12px; border: 1px solid transparent; }
QTabWidget#scrapTools QTabBar::tab:selected { background: {{paper}}; color: {{navInk}}; border-color: {{line}}; border-bottom-color: {{paper}}; border-top-left-radius: 8px; border-top-right-radius: 8px; }
QTabWidget#scrapTools QTabBar::tab:hover:!selected { background: {{soft}}; }
QTabWidget#moodHistoryTabs::pane { background: {{page}}; border: 1px solid {{line}}; border-radius: 9px; }
QTabWidget#moodHistoryTabs QTabBar::tab {
  color: {{muted}}; background: {{paper}}; padding: 7px 12px; margin-right: 4px;
  border: 1px solid {{line}}; border-top-left-radius: 8px; border-top-right-radius: 8px;
}
QTabWidget#moodHistoryTabs QTabBar::tab:selected { background: {{soft}}; color: {{navInk}}; }
QWidget#moodYearPage, QWidget#moodReportPage, QWidget#moodYearSheet, QWidget#moodReportSheet { background: {{page}}; }
QLabel[moodMetric="true"] { color: {{ink}}; font-size: 20px; font-weight: bold; }
QWidget#exchangePage QPushButton { padding: 5px 8px; }
QWidget#exchangePage QPushButton[role="primary"] { padding: 5px 10px; }
QFrame#exchangeShelf { background: {{writingPaper}}; border: 1px solid {{line}}; border-radius: 8px; }
QLabel#exchangeShelfTitle, QLabel#exchangeBookTitle {
  font-family: "SimSun", "Noto Serif CJK SC", Georgia; font-weight: bold; font-size: 20px;
}
QLabel#exchangeMeta, QLabel#exchangeFeedback, QLabel#exchangeEmpty { color: {{muted}}; font-size: 12px; }
QLabel#exchangeEmpty { padding: 16px 4px; }
QListWidget#exchangeBooks { background: transparent; border: none; outline: 0; }
QListWidget#exchangeBooks::item { border: 1px solid transparent; border-radius: 5px; padding: 6px; }
QListWidget#exchangeBooks::item:hover { background: {{soft}}; }
QListWidget#exchangeBooks::item:selected { background: {{navFill}}; color: {{navInk}}; border-color: {{line}}; }
QScrollArea#exchangeLetters { background: {{writingPaper}}; border: 1px solid {{line}}; border-radius: 7px; }
QWidget#exchangeLetterSheet { background: {{writingPaper}}; }
QFrame#exchangeLetter { background: {{paper}}; border: 1px solid {{line}}; border-radius: 5px; }
QFrame#exchangeLetter[mine="true"] { background: {{envelopeFill}}; border-color: {{envelopeLine}}; }
QFrame#exchangeSticky { border: 1px solid #d8bd93; border-radius: 4px; background: #f8e7b7; }
QFrame#exchangeSticky[noteColor="peach"] { background: #f7dacc; border-color: #ddb39d; }
QFrame#exchangeSticky[noteColor="sage"] { background: #e4ebd7; border-color: #bdc9aa; }
QFrame#exchangeSticky[noteColor="lilac"] { background: #ebe0f1; border-color: #cfbcd9; }
QFrame#exchangeSticky QLabel { color: #4f4037; }
QDialog { background: {{paper}}; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid {{focus}}; border-radius: 4px; background: {{paper}}; }
QCheckBox::indicator:checked { background: {{accent}}; border-color: {{accent}}; image: url(:/diary/check.png); }
QCheckBox::indicator:focus { border-color: {{accent}}; }
QSlider#soundVolume::groove:horizontal { background: {{line}}; height: 5px; border-radius: 2px; }
QSlider#soundVolume::sub-page:horizontal { background: {{accent}}; border-radius: 2px; }
QSlider#soundVolume::handle:horizontal {
  background: {{paper}}; border: 1px solid {{accent}}; width: 12px; margin: -4px 0; border-radius: 6px;
}
QStatusBar { background: {{sidebar}}; color: {{muted}}; }
QScrollBar:vertical { background: transparent; width: 9px; }
QScrollBar:horizontal { background: transparent; height: 9px; }
QScrollBar::handle { background: {{line}}; border-radius: 4px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: {{focus}}; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)");
  const QStringList values = paletteColors(current());
  for (qsizetype i = 0; i < tokens.size(); ++i)
    qss.replace(QStringLiteral("{{") + tokens[i] + QStringLiteral("}}"), values[i]);
  return qss;
}

} // namespace Theme
