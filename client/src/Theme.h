#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QMap>
#include <QString>
#include <QStringList>

struct Palette {
  QColor page, ink, muted, line, paper, accent, accentHover, soft, sidebar;
  QColor navFill, navInk, dayFill, dayInk, writingPaper, envelopeFill, envelopeLine, stampFill, stampInk;
  QColor hero, heroLine, brand, focus;
  QString name;
};

namespace Theme {
  enum class Icon { Book, Journal, Letter, Scrapbook, Exchange, Search, Dot };

  const QStringList& moodKeys();
  QString moodLabel(const QString& mood);
  QColor moodColor(const QString& mood);

  const QMap<QString, Palette>& palettes();
  const QStringList& themeKeys();
  const Palette& current();
  const QString& key();
  void setCurrent(const QString& key);
  QFont serif(int size);
  QIcon icon(Icon type, const QColor& color, int size = 18);
  bool motionEnabled();
  QString stylesheet();
}
