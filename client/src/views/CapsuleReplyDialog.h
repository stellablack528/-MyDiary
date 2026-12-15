#pragma once

#include "../models/CapsuleReply.h"
#include "../models/DiaryEntry.h"
#include <QDialog>

class JournalPaper;
class QLabel;
class MoodPicker;
class QPushButton;

class CapsuleReplyDialog final : public QDialog {
  Q_OBJECT

public:
  explicit CapsuleReplyDialog(const DiaryEntry& original, QWidget* parent = nullptr);

protected:
  void reject() override;

private:
  void saveReply();
  void previewPoster();
  void showStatus(const QString& message, bool error = false);
  QString replyDate() const;

  DiaryEntry m_original;
  CapsuleReply m_savedReply;
  JournalPaper* m_originalBody = nullptr;
  JournalPaper* m_replyBody = nullptr;
  MoodPicker* m_mood = nullptr;
  QLabel* m_replyStamp = nullptr;
  QLabel* m_status = nullptr;
  QPushButton* m_save = nullptr;
  QPushButton* m_preview = nullptr;
  bool m_loaded = false;
};
