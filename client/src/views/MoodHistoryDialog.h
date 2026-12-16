#pragma once
#include <QDialog>
#include "../models/MoodHistory.h"

class MoodHistoryDialog final : public QDialog {
public:
  MoodHistoryDialog(const MoodHistory& history, const QDate& today, QWidget* parent = nullptr);

private:
  const MoodHistory m_history;
};
