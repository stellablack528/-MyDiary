#pragma once
#include <QDialog>
#include "../models/DiaryEntry.h"
#include "../network/CapsuleVault.h"

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class JournalPaper;
class MoodPicker;

class EditorDialog : public QDialog {
  Q_OBJECT
public:
  explicit EditorDialog(QWidget* parent = nullptr);

  void createNew(const QString& date, bool isCapsule);
  void editExisting(const DiaryEntry& entry);

  bool saved() const { return m_saved; }
  DiaryEntry result() const { return m_result; }

protected:
  void showEvent(QShowEvent* event) override;
  void reject() override;

private slots:
  void onCapsuleToggled(bool checked);
  void applyShortcut(int months);
  void submit();

private:
  QDateEdit* m_date;
  QLineEdit* m_title;
  JournalPaper* m_body;
  QComboBox* m_paperChoice;
  QCheckBox* m_capsule;
  QWidget* m_capsuleSettings;
  QDateEdit* m_unlockDate;
  QLabel* m_error;
  QLabel* m_capsuleHint;
  QLabel* m_heading;
  QPushButton* m_save;
  MoodPicker* m_moodPicker;

  DiaryEntry m_result;
  bool m_saved = false;
  bool m_sealing = false;
  std::optional<capsule::PendingSeal> m_pendingSeal;
  QString m_today;

  void buildUi();
  void setPaperChoice(const QString& key);
  void gather();
  bool validate();
  void showSealMessage(const QString& message);
};
