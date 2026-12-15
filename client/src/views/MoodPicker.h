#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QButtonGroup;

class MoodPicker : public QWidget {
public:
  explicit MoodPicker(QWidget* parent = nullptr, bool narrow = false);
  static QString displayEmoji(const QString& emoji, const QString& legacyKey);
  static QFont emojiFont(int size);
  static bool acceptsEmoji(const QString& input);

  void setMood(const QString& emoji, const QString& legacyKey);
  QString emoji() const { return m_emoji; }
  QString legacyKey() const { return m_legacyKey; }

private:
  void choose(const QString& emoji);
  void pickMore();

  QButtonGroup* m_choices;
  QLabel* m_selection;
  QPushButton* m_clear;
  QString m_emoji;
  QString m_legacyKey;
};
