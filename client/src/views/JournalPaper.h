#pragma once

#include <QIcon>
#include <QPlainTextEdit>

class JournalPaper : public QPlainTextEdit {
public:
  explicit JournalPaper(QWidget* parent = nullptr);
  static const QList<QPair<QString, QString>>& styles();
  static QIcon swatch(const QString& key);
  void setPaper(const QString& key);

protected:
  void paintEvent(QPaintEvent* event) override;

private:
  QString m_paper = QStringLiteral("plain");
};
