#pragma once
#include <QMainWindow>
#include <QSet>
#include <QVector>
#include <memory>
#include "models/DiaryEntry.h"
#include "models/MoodHistory.h"

class QComboBox;
class QAbstractButton;
class QButtonGroup;
class QDateEdit;
class QFrame;
class QLabel;
class QKeyEvent;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class QVariantAnimation;
class CalendarView;
class HeroBanner;
class ScrapbookView;
class ExchangePage;
class CompanionWindow;

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;
  void runScreenshots(const QString& dir);

protected:
  void keyPressEvent(QKeyEvent* event) override;

private slots:
  void refreshEntries();
  void onDateSelected(const QString& date);
  void onSearchChanged(const QString& text);
  void switchPage(int index);
  void onWrite();
  void onOpenJournalItem(QListWidgetItem* item);
  void onOpenCapsuleItem(QListWidgetItem* item);
  void loadScrapbook();
  void saveScrapbook();
  void exportScrapbook();
  void addScrapText();
  void importScrapImage();
  void onThemeChanged(int index);

private:
  QVector<DiaryEntry> m_entries;
  QVector<DiaryEntry> m_viewEntries;
  MoodHistory m_moodHistory;
  QDate m_reportDate;
  QString m_selectedDate;
  QString m_query;
  int m_page = 0;

  QFrame* m_sidebar = nullptr;
  QButtonGroup* m_navGroup = nullptr;
  QLabel* m_brandIcon = nullptr;
  QLabel* m_localDot = nullptr;
  QStackedWidget* m_stack = nullptr;
  QLabel* m_eyebrow = nullptr;
  QLabel* m_pageTitle = nullptr;
  QPushButton* m_headerWrite = nullptr;
  HeroBanner* m_hero = nullptr;
  QListWidget* m_journalList = nullptr;
  QListWidget* m_capsuleList = nullptr;
  QWidget* m_journalEmpty = nullptr;
  QWidget* m_capsuleEmpty = nullptr;
  QLabel* m_journalEmptyTitle = nullptr;
  QLabel* m_journalEmptyCopy = nullptr;
  QPushButton* m_journalEmptyAction = nullptr;
  QPushButton* m_clearFilter = nullptr;
  QLabel* m_entriesHeading = nullptr;
  CalendarView* m_calendar = nullptr;
  QLineEdit* m_search = nullptr;
  QAbstractButton* m_capsuleNav = nullptr;
  ExchangePage* m_exchangePage = nullptr;
#ifndef Q_OS_ANDROID
  std::unique_ptr<CompanionWindow> m_companion;
  void showCompanion();
#endif
  QComboBox* m_themePicker = nullptr;
  QVariantAnimation* m_pageAnim = nullptr;
  QWidget* m_animatingPage = nullptr;

  ScrapbookView* m_scrapView = nullptr;
  QDateEdit* m_scrapDate = nullptr;
  QComboBox* m_paperCombo = nullptr;
  QComboBox* m_frameCombo = nullptr;

  void buildSidebar();
  void buildJournalPage();
  void buildCapsulePage();
  void buildScrapbookPage();
  void buildExchangePage();
  void rebuildJournalList();
  void rebuildCapsuleList();
  void updateCalendarMarks();
  void refreshMoodReports(const QDate& today);
  void createEntryItem(QListWidget* list, const DiaryEntry& e, bool capsule);
  void resetJournalFilter();
  void writeEntry(const QString& date, bool capsule);
  void openReader(const QString& id);
  void presentReader(const DiaryEntry& entry);
  void editEntry(const DiaryEntry& e);
  void confirmDelete(const DiaryEntry& e);
  void revealCapsule(const QString& id);
  QSet<QString> m_openingCapsules;
  void openScrapbookFor(const QString& date);
  void notify(const QString& msg);
  void applyTheme(const QString& key, bool animate);
  void updateThemeIcons();
  void fadeInPage();
  void playStampAnimation();

  QString m_shotDir;
  int m_shotTheme = 0;
  int m_shotPage = 0;
  QVector<QString> m_testIds;
  QString m_testScrapDate;
  void nextShot();
  void seedTestData();
  void cleanupTestData();
};
