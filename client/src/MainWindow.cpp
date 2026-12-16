#include "MainWindow.h"
#ifndef Q_OS_ANDROID
#include "companion/CompanionWindow.h"
#endif
#include "Theme.h"
#include "audio/Soundscape.h"
#include "database/Database.h"
#include "network/ApiClient.h"
#include "network/CapsuleVault.h"
#include "platform/FormFactor.h"
#include "views/CalendarView.h"
#include "views/CapsuleReplyDialog.h"
#include "views/EditorDialog.h"
#include "views/EnvelopeWidget.h"
#include "views/ExchangePage.h"
#include "views/HeroBanner.h"
#include "views/EntryCardDelegate.h"
#include "views/JournalPaper.h"
#include "views/MoodPicker.h"
#include "views/MoodHistoryDialog.h"
#include "views/ScrapbookView.h"
#include "views/SoundscapeDialog.h"
#include "views/AssetLibrary.h"
#include <QAbstractAnimation>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QInputDialog>
#include <QFont>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGraphicsScene>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QKeyEvent>
#include <QLabel>
#include <QPropertyAnimation>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QScrollArea>
#include <QScroller>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QTimeZone>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace {
QString weekday(const QDate& d) {
  static const char* wd[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
  return QString::fromUtf8(wd[d.dayOfWeek() - 1]);
}

QString capsuleStatus(const DiaryEntry& e) {
  if (e.status == QStringLiteral("sealed")) return QStringLiteral("距离拆信还有 %1 天").arg(e.daysLeft);
  if (e.status == QStringLiteral("ready")) return QStringLiteral("可以拆信了");
  if (e.status == QStringLiteral("opened")) return QStringLiteral("已拆封");
  return QString();
}

QLabel* heading(const QString& text, const char* role = "sectionTitle") {
  auto* label = new QLabel(text);
  label->setObjectName(QString::fromLatin1(role));
  label->setTextFormat(Qt::PlainText);
  return label;
}

QLabel* mutedLabel(const QString& text) {
  auto* label = new QLabel(text);
  label->setProperty("muted", true);
  label->setTextFormat(Qt::PlainText);
  return label;
}

QFrame* panel() {
  auto* frame = new QFrame;
  frame->setProperty("panel", true);
  return frame;
}

QListWidget* entryList() {
  auto* list = new QListWidget;
  list->setObjectName(QStringLiteral("entryList"));
  list->setItemDelegate(new EntryCardDelegate(list));
  list->setSelectionMode(QAbstractItemView::SingleSelection);
  list->setMouseTracking(true);
  list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  return list;
}
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle(QStringLiteral("心屿日记 SoulHarbor"));
  const bool compact = FormFactor::compact();
  resize(compact ? QSize(390, 844) : QSize(1180, 780));
  setMinimumSize(compact ? QSize(320, 420) : QSize(860, 610));

  if (!Database::instance().open(Database::defaultDataDir()))
    QMessageBox::critical(this, QStringLiteral("打开失败"), Database::instance().lastError());

  m_stack = new QStackedWidget;
  buildSidebar();
  buildJournalPage();
  buildCapsulePage();
  buildScrapbookPage();
  buildExchangePage();

  auto* central = new QWidget;
  central->setObjectName(compact ? QStringLiteral("mobileCentral") : QStringLiteral("central"));
  auto* root = new QBoxLayout(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, central);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);

  auto* content = new QWidget;
  auto* contentLayout = new QVBoxLayout(content);
  contentLayout->setContentsMargins(compact ? QMargins(14, 14, 14, 7) : QMargins(40, 28, 40, 24));
  contentLayout->setSpacing(compact ? 11 : 19);

  auto* masthead = new QWidget;
  auto* mh = new QHBoxLayout(masthead);
  mh->setContentsMargins(0, 0, 0, 0);
  auto* titles = new QVBoxLayout;
  titles->setSpacing(4);
  m_eyebrow = new QLabel;
  m_eyebrow->setObjectName(QStringLiteral("eyebrow"));
  m_pageTitle = new QLabel;
  m_pageTitle->setObjectName(compact ? QStringLiteral("mobilePageTitle") : QStringLiteral("pageTitle"));
  titles->addWidget(m_eyebrow);
  titles->addWidget(m_pageTitle);
  mh->addLayout(titles);
  mh->addStretch();
  mh->setSpacing(10);
  auto* sound = new QPushButton(QStringLiteral("声音"));
  sound->setObjectName(QStringLiteral("openSoundscape"));
  sound->setProperty("role", "secondary");
  connect(sound, &QPushButton::clicked, this, [this] { SoundscapeDialog(this).exec(); });
  mh->addWidget(sound, 0, Qt::AlignVCenter);
  m_themePicker = new QComboBox;
  m_themePicker->setAccessibleName(QStringLiteral("配色主题"));
  m_themePicker->setMinimumWidth(compact ? 108 : 132);
  m_themePicker->setIconSize(QSize(14, 14));
  for (const QString& key : Theme::themeKeys()) {
    const auto& pal = Theme::palettes().constFind(key).value();
    m_themePicker->addItem(Theme::icon(Theme::Icon::Dot, pal.accent, 14), pal.name, key);
  }
  m_themePicker->setCurrentIndex(m_themePicker->findData(Theme::key()));
  connect(m_themePicker, &QComboBox::currentIndexChanged, this, &MainWindow::onThemeChanged);
  mh->addWidget(m_themePicker, 0, Qt::AlignVCenter);
  m_headerWrite = new QPushButton(QStringLiteral("＋ 写一篇"));
  m_headerWrite->setProperty("role", "primary");
  connect(m_headerWrite, &QPushButton::clicked, this, &MainWindow::onWrite);
  mh->addWidget(m_headerWrite, 0, Qt::AlignVCenter);
  contentLayout->addWidget(masthead);
  contentLayout->addWidget(m_stack, 1);

  if (compact) {
    root->addWidget(content, 1);
    root->addWidget(m_sidebar);
    auto* status = statusBar();
    status->setSizeGripEnabled(false);
    status->hide();
    connect(status, &QStatusBar::messageChanged, status, [status](const QString& message) {
      status->setVisible(!message.isEmpty());
    });
  } else {
    root->addWidget(m_sidebar);
    root->addWidget(content, 1);
  }
  setCentralWidget(central);
  Soundscape::instance();

  updateThemeIcons();
  switchPage(0);
  refreshEntries();
  auto* reportClock = new QTimer(this);
  connect(reportClock, &QTimer::timeout, this, [this] {
    const QDate today = QDate::fromString(Database::instance().today(), Qt::ISODate);
    if (today != m_reportDate) refreshEntries();
  });
  reportClock->start(60 * 1000);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildSidebar() {
  m_sidebar = new QFrame;
  if (FormFactor::compact()) {
    m_sidebar->setObjectName(QStringLiteral("mobileNavigation"));
    auto* row = new QHBoxLayout(m_sidebar);
    row->setContentsMargins(8, 4, 8, 4);
    row->setSpacing(4);
    m_navGroup = new QButtonGroup(this);
    const QStringList labels = {QStringLiteral("日记"), QStringLiteral("胶囊"),
      QStringLiteral("手账"), QStringLiteral("交换")};
    for (int id = 0; id < labels.size(); ++id) {
      auto* button = new QToolButton;
      button->setObjectName(QStringLiteral("mobileNav_%1").arg(id));
      button->setCheckable(true);
      button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
      button->setText(labels[id]);
      button->setIconSize(QSize(20, 20));
      button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
      m_navGroup->addButton(button, id);
      row->addWidget(button, 1);
    }
    m_capsuleNav = m_navGroup->button(1);
    connect(m_navGroup, &QButtonGroup::idClicked, this, &MainWindow::switchPage);
    return;
  }
  m_sidebar->setObjectName(QStringLiteral("sidebar"));
  m_sidebar->setFixedWidth(208);
  auto* v = new QVBoxLayout(m_sidebar);
  v->setContentsMargins(17, 28, 17, 19);
  v->setSpacing(6);

  auto* brand = heading(QStringLiteral("心屿日记"), "brand");
  auto* brandSub = new QLabel(QStringLiteral("SoulHarbor"));
  brandSub->setObjectName(QStringLiteral("brandSub"));
  auto* brandRow = new QHBoxLayout;
  brandRow->setSpacing(10);
  m_brandIcon = new QLabel;
  m_brandIcon->setObjectName(QStringLiteral("brandIcon"));
  m_brandIcon->setFixedSize(38, 40);
  m_brandIcon->setAlignment(Qt::AlignCenter);
  brandRow->addWidget(m_brandIcon);
  auto* brandWords = new QVBoxLayout;
  brandWords->setSpacing(2);
  brandWords->addWidget(brand);
  brandWords->addWidget(brandSub);
  brandRow->addLayout(brandWords, 1);
  v->addLayout(brandRow);
  v->addSpacing(27);

  m_navGroup = new QButtonGroup(this);
  m_navGroup->setExclusive(true);
  auto addNav = [&](const QString& text, int id) {
    auto* b = new QPushButton(text);
    b->setObjectName(QStringLiteral("navButton"));
    b->setCheckable(true);
    b->setIconSize(QSize(19, 19));
    m_navGroup->addButton(b, id);
    v->addWidget(b);
    return b;
  };
  addNav(QStringLiteral("我的日记"), 0);
  m_capsuleNav = addNav(QStringLiteral("时间胶囊"), 1);
  addNav(QStringLiteral("手账工作台"), 2);
  addNav(QStringLiteral("心灵交换屋"), 3);
  m_navGroup->button(0)->setChecked(true);
  connect(m_navGroup, &QButtonGroup::idClicked, this, &MainWindow::switchPage);

  v->addStretch();
#ifndef Q_OS_ANDROID
  auto* companion = new QPushButton(QStringLiteral("姜饼人桌面挂件"));
  companion->setObjectName(QStringLiteral("openCompanion"));
  companion->setProperty("role", "secondary");
  companion->setToolTip(QStringLiteral("点击姜饼人随手记，右键开始专注。"));
  connect(companion, &QPushButton::clicked, this, &MainWindow::showCompanion);
  v->addWidget(companion);
  v->addSpacing(8);
#endif

  auto* localRow = new QHBoxLayout;
  localRow->setSpacing(5);
  m_localDot = new QLabel;
  localRow->addWidget(m_localDot);
  auto* note = mutedLabel(QStringLiteral("日记存放在这台电脑"));
  note->setObjectName(QStringLiteral("localNote"));
  localRow->addWidget(note, 1);
  v->addLayout(localRow);
}

#ifndef Q_OS_ANDROID
void MainWindow::showCompanion() {
  if (!m_companion) {
    m_companion = std::make_unique<CompanionWindow>();
    connect(m_companion.get(), &CompanionWindow::restoreRequested, this, [this] {
      // Keep one visible top-level window throughout the transition.
      show();
      m_companion->hide();
      raise();
      activateWindow();
    });
    connect(m_companion.get(), &CompanionWindow::moodRecorded, this, &MainWindow::refreshEntries);
    connect(m_companion.get(), &CompanionWindow::focusFinished, this, [this] {
      if (isVisible()) notify(QStringLiteral("专注结束，姜饼人准备了热可可。"));
    });
  }
  m_companion->showOn(screen());
  hide();
}
#endif

void MainWindow::buildJournalPage() {
  const bool compact = FormFactor::compact();
  auto* page = new QWidget;
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(compact ? 12 : 21);

  m_hero = new HeroBanner;
  if (compact) m_hero->setMinimumHeight(148);
  auto* wl = new QHBoxLayout(m_hero);
  wl->setContentsMargins(compact ? QMargins(16, 10, 12, 10) : QMargins(29, 18, 24, 18));
  auto* copy = new QVBoxLayout;
  copy->setSpacing(7);
  copy->addStretch();
  copy->addWidget(heading(QStringLiteral("今天，想写点什么？"), compact ? "mobileHeroTitle" : "heroTitle"));
  copy->addWidget(mutedLabel(QStringLiteral("一句话，或者只留一个心情。")));
  copy->addSpacing(7);
  auto* todayWrite = new QPushButton(QStringLiteral("写今天的日记  ↗"));
  todayWrite->setObjectName(QStringLiteral("todayWrite"));
  todayWrite->setProperty("role", "paper");
  connect(todayWrite, &QPushButton::clicked, this, [this] { writeEntry(Database::instance().today(), false); });
  copy->addWidget(todayWrite, 0, Qt::AlignLeft);
  copy->addStretch();
  wl->addLayout(copy, 1);
  v->addWidget(m_hero);

  auto* row = new QHBoxLayout;
  row->setSpacing(21);
  auto* entries = new QVBoxLayout;
  entries->setSpacing(10);
  auto* entriesTop = new QHBoxLayout;
  m_entriesHeading = heading(QStringLiteral("日记记录"));
  entriesTop->addWidget(m_entriesHeading);
  entriesTop->addStretch();
  auto* history = new QPushButton(QStringLiteral("情绪光谱"));
  history->setObjectName(QStringLiteral("openMoodHistory"));
  history->setProperty("role", "secondary");
  connect(history, &QPushButton::clicked, this, [this] {
    const auto today = QDate::fromString(Database::instance().today(), Qt::ISODate);
    refreshMoodReports(today);
    if (!m_reportDate.isValid()) {
      notify(QStringLiteral("暂时无法读取本机的心情记录。"));
      return;
    }
    MoodHistoryDialog(m_moodHistory, today, this).exec();
  });
  entriesTop->addWidget(history);
  if (compact) {
    auto* calendar = new QPushButton(QStringLiteral("日历"));
    calendar->setObjectName(QStringLiteral("openMobileCalendar"));
    connect(calendar, &QPushButton::clicked, this, [this] {
      QDialog dialog(this);
      dialog.setWindowTitle(QStringLiteral("心情日历"));
      auto* body = new QVBoxLayout(&dialog);
      m_calendar->setParent(&dialog);
      body->addWidget(m_calendar, 0, Qt::AlignHCenter);
      auto* close = new QPushButton(QStringLiteral("返回"));
      body->addWidget(close, 0, Qt::AlignRight);
      connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
      connect(m_calendar, &CalendarView::dateSelected, &dialog, &QDialog::accept);
      m_calendar->show();
      dialog.exec();
      m_calendar->setParent(this);
      m_calendar->hide();
    });
    entriesTop->addWidget(calendar);
  }
  m_clearFilter = new QPushButton(QStringLiteral("查看全部"));
  m_clearFilter->setProperty("role", "link");
  m_clearFilter->hide();
  connect(m_clearFilter, &QPushButton::clicked, this, &MainWindow::resetJournalFilter);
  entriesTop->addWidget(m_clearFilter);
  entries->addLayout(entriesTop);
  m_search = new QLineEdit;
  m_search->setPlaceholderText(QStringLiteral("搜索标题或正文"));
  m_search->setAccessibleName(QStringLiteral("搜索日记"));
  m_search->setMinimumHeight(38);
  m_search->setClearButtonEnabled(true);
  auto* searchIcon = m_search->addAction(QIcon(), QLineEdit::LeadingPosition);
  searchIcon->setObjectName(QStringLiteral("searchIcon"));
  connect(m_search, &QLineEdit::textChanged, this, &MainWindow::onSearchChanged);
  entries->addWidget(m_search);

  m_journalList = entryList();
  m_journalList->setAccessibleName(QStringLiteral("日记记录"));
  if (compact) {
    connect(m_journalList, &QListWidget::itemClicked, this, &MainWindow::onOpenJournalItem);
    QScroller::grabGesture(m_journalList->viewport(), QScroller::TouchGesture);
  } else {
    connect(m_journalList, &QListWidget::itemActivated, this, &MainWindow::onOpenJournalItem);
  }
  entries->addWidget(m_journalList, 1);

  m_journalEmpty = panel();
  m_journalEmpty->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
  auto* empty = new QVBoxLayout(m_journalEmpty);
  empty->setContentsMargins(14, 19, 14, 19);
  empty->setSpacing(8);
  m_journalEmptyTitle = heading(QStringLiteral("还没有日记"));
  m_journalEmptyCopy = mutedLabel(QStringLiteral("留下一点今天的事，或记下此刻的心情。"));
  m_journalEmptyCopy->setWordWrap(true);
  m_journalEmptyTitle->setAlignment(Qt::AlignCenter);
  m_journalEmptyCopy->setAlignment(Qt::AlignCenter);
  m_journalEmptyAction = new QPushButton;
  m_journalEmptyAction->setProperty("role", "link");
  connect(m_journalEmptyAction, &QPushButton::clicked, this, [this] {
    if (!m_query.isEmpty()) resetJournalFilter();
    else onWrite();
  });
  empty->addWidget(m_journalEmptyTitle);
  empty->addWidget(m_journalEmptyCopy);
  empty->addWidget(m_journalEmptyAction, 0, Qt::AlignHCenter);
  entries->addWidget(m_journalEmpty);
  entries->addStretch();
  row->addLayout(entries, 1);
  m_calendar = new CalendarView(compact ? this : nullptr);
  connect(m_calendar, &CalendarView::dateSelected, this, &MainWindow::onDateSelected);
  if (compact) m_calendar->hide();
  else row->addWidget(m_calendar, 0, Qt::AlignTop);
  v->addLayout(row, 1);

  m_stack->addWidget(page);
}

void MainWindow::buildCapsulePage() {
  const bool compact = FormFactor::compact();
  auto* page = new QWidget;
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(15);
  auto* intro = panel();
  auto* info = new QVBoxLayout(intro);
  info->setContentsMargins(22, 17, 22, 18);
  info->setSpacing(6);
  info->addWidget(heading(QStringLiteral("寄给未来的自己")));
  info->addWidget(mutedLabel(QStringLiteral("选一个日子，把想说的话留到那天再读。")));
  if (compact) {
    auto* compose = new QPushButton(QStringLiteral("＋ 写一封信"));
    compose->setProperty("role", "primary");
    connect(compose, &QPushButton::clicked, this, &MainWindow::onWrite);
    info->addWidget(compose, 0, Qt::AlignLeft);
  }
  v->addWidget(intro);
  v->addWidget(heading(QStringLiteral("我的信件")));
  m_capsuleList = entryList();
  m_capsuleList->setAccessibleName(QStringLiteral("时间胶囊信件"));
  if (compact) {
    connect(m_capsuleList, &QListWidget::itemClicked, this, &MainWindow::onOpenCapsuleItem);
    QScroller::grabGesture(m_capsuleList->viewport(), QScroller::TouchGesture);
  } else {
    connect(m_capsuleList, &QListWidget::itemActivated, this, &MainWindow::onOpenCapsuleItem);
  }
  v->addWidget(m_capsuleList, 1);
  m_capsuleEmpty = panel();
  auto* empty = new QVBoxLayout(m_capsuleEmpty);
  empty->setContentsMargins(18, 23, 18, 23);
  auto* noLetters = mutedLabel(QStringLiteral("这里还没有封存的信。"));
  empty->addWidget(noLetters, 0, Qt::AlignHCenter);
  if (!compact) {
    auto* write = new QPushButton(QStringLiteral("写第一封信"));
    write->setProperty("role", "link");
    connect(write, &QPushButton::clicked, this, &MainWindow::onWrite);
    empty->addWidget(write, 0, Qt::AlignHCenter);
  }
  v->addWidget(m_capsuleEmpty);
  v->addStretch();
  m_stack->addWidget(page);
}

void MainWindow::buildScrapbookPage() {
  const bool compact = FormFactor::compact();
  auto* page = new QWidget;
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(12);
  m_scrapView = new ScrapbookView;

  auto* bar = panel();
  auto* paperRow = new QHBoxLayout;
  paperRow->setSpacing(7);
  auto* actions = new QHBoxLayout;
  actions->setSpacing(7);
  auto* document = new QBoxLayout(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, bar);
  document->setContentsMargins(13, 10, 13, 10);
  document->setSpacing(7);
  m_scrapDate = new QDateEdit;
  m_scrapDate->setAccessibleName(QStringLiteral("手账日期"));
  m_scrapDate->setCalendarPopup(true);
  m_scrapDate->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
  const QDate today = QDate::fromString(Database::instance().today(), Qt::ISODate);
  m_scrapDate->setDate(today);
  m_scrapDate->setMaximumDate(today);
  connect(m_scrapDate, &QDateEdit::dateChanged, this, &MainWindow::loadScrapbook);
  paperRow->addWidget(mutedLabel(QStringLiteral("日期")));
  paperRow->addWidget(m_scrapDate);

  m_paperCombo = new QComboBox;
  m_paperCombo->setAccessibleName(QStringLiteral("手账纸张"));
  m_paperCombo->addItem(QStringLiteral("奶油纯色"), QStringLiteral("cream"));
  m_paperCombo->addItem(QStringLiteral("复古方格"), QStringLiteral("grid"));
  m_paperCombo->addItem(QStringLiteral("横线信笺"), QStringLiteral("lined"));
  m_paperCombo->addItem(QStringLiteral("微光星空"), QStringLiteral("star"));
  m_paperCombo->addItem(QStringLiteral("点阵便签"), QStringLiteral("dots"));
  m_paperCombo->addItem(QStringLiteral("牛皮纸"), QStringLiteral("kraft"));
  m_paperCombo->addItem(QStringLiteral("五线谱"), QStringLiteral("music"));
  m_paperCombo->addItem(QStringLiteral("做旧纸"), QStringLiteral("vintage"));
  connect(m_paperCombo, &QComboBox::currentIndexChanged, this, [this] {
    m_scrapView->setPaper(m_paperCombo->currentData().toString());
  });
  paperRow->addWidget(mutedLabel(QStringLiteral("纸张")));
  paperRow->addWidget(m_paperCombo, compact ? 1 : 0);
  document->addLayout(paperRow);
  if (!compact) document->addStretch();

  auto* exportButton = new QPushButton(QStringLiteral("导出 PNG"));
  connect(exportButton, &QPushButton::clicked, this, &MainWindow::exportScrapbook);
  actions->addWidget(exportButton);
  auto* save = new QPushButton(QStringLiteral("保存手账"));
  save->setProperty("role", "primary");
  connect(save, &QPushButton::clicked, this, &MainWindow::saveScrapbook);
  actions->addWidget(save);
  document->addLayout(actions);

  auto* toolbox = new QTabWidget;
  toolbox->setObjectName(QStringLiteral("scrapTools"));
  if (!compact) toolbox->setFixedWidth(246);
  toolbox->setUsesScrollButtons(false);
  auto* materials = new QWidget;
  auto* insert = new QVBoxLayout(materials);
  insert->setContentsMargins(12, 12, 12, 12);
  insert->setSpacing(8);
  auto* addText = new QPushButton(QStringLiteral("文字便签"));
  connect(addText, &QPushButton::clicked, this, &MainWindow::addScrapText);
  auto* shortcuts = new QHBoxLayout;
  shortcuts->addWidget(addText, 1);

  auto* library = new QPushButton(QStringLiteral("素材库"));
  connect(library, &QPushButton::clicked, this, [this] {
    AssetLibraryDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    const AssetPick pick = dialog.result();
    if (pick.kind == AssetPick::OfficialSticker) m_scrapView->addSticker(pick.stickerKind);
    else if (!pick.imagePath.isEmpty()) m_scrapView->addImage(pick.imagePath, m_frameCombo->currentData().toString());
  });
  shortcuts->addWidget(library, 1);
  insert->addLayout(shortcuts);
  insert->addSpacing(6);
  insert->addWidget(mutedLabel(QStringLiteral("贴纸和胶带")));
  auto* stickerGrid = new QGridLayout;
  stickerGrid->setSpacing(6);
  int stickerIndex = 0;
  for (const auto& asset : AssetLibrary::officialAssets()) {
    auto* button = new QToolButton;
    button->setObjectName(QStringLiteral("stickerTile"));
    button->setIcon(QIcon(AssetLibrary::officialIcon(asset.kind)));
    button->setIconSize(QSize(30, 30));
    button->setToolTip(asset.name);
    button->setAccessibleName(QStringLiteral("添加") + asset.name);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(button, &QToolButton::clicked, this, [this, kind = asset.kind] { m_scrapView->addSticker(kind); });
    stickerGrid->addWidget(button, stickerIndex / 4, stickerIndex % 4);
    ++stickerIndex;
  }
  insert->addLayout(stickerGrid);

  m_frameCombo = new QComboBox;
  m_frameCombo->setAccessibleName(QStringLiteral("导入图片的相框样式"));
  m_frameCombo->addItem(QStringLiteral("无边框"), QStringLiteral("NONE"));
  m_frameCombo->addItem(QStringLiteral("拍立得白边"), QStringLiteral("POLAROID"));
  m_frameCombo->addItem(QStringLiteral("圆角卡片"), QStringLiteral("ROUNDED"));
  m_frameCombo->addItem(QStringLiteral("胶带粘贴"), QStringLiteral("TAPE"));
  insert->addSpacing(6);
  insert->addWidget(mutedLabel(QStringLiteral("图片边框")));
  auto* photoTools = new QHBoxLayout;
  photoTools->addWidget(m_frameCombo, 1);
  auto* image = new QPushButton(QStringLiteral("导入图片"));
  connect(image, &QPushButton::clicked, this, &MainWindow::importScrapImage);
  photoTools->addWidget(image);
  insert->addLayout(photoTools);
  insert->addStretch();
  toolbox->addTab(materials, QStringLiteral("素材"));

  auto* drawingTools = new QWidget;
  auto* drawing = new QVBoxLayout(drawingTools);
  drawing->setContentsMargins(12, 12, 12, 12);
  drawing->setSpacing(8);
  auto* modes = new QButtonGroup(page);
  auto* canvasTools = new QHBoxLayout;
  canvasTools->setSpacing(6);
  const auto addMode = [&](const QString& label, ScrapbookView::ToolMode mode) {
    auto* button = new QPushButton(label);
    button->setCheckable(true);
    button->setProperty("role", "secondary");
    modes->addButton(button, mode);
    canvasTools->addWidget(button);
    return button;
  };
  addMode(QStringLiteral("选择"), ScrapbookView::SelectTool)->setChecked(true);
  addMode(QStringLiteral("画笔"), ScrapbookView::PenTool);
  addMode(QStringLiteral("橡皮"), ScrapbookView::EraserTool);
  connect(modes, &QButtonGroup::idClicked, this, [this, toolbox, drawingTools](int mode) {
    m_scrapView->setTool(static_cast<ScrapbookView::ToolMode>(mode));
    if (mode == ScrapbookView::PenTool) toolbox->setCurrentWidget(drawingTools);
  });
  drawing->addWidget(heading(QStringLiteral("画笔设置")));
  auto* penColor = new QPushButton(QStringLiteral("画笔颜色"));
  penColor->setIconSize(QSize(18, 18));
  auto refreshPen = [this, penColor] {
    penColor->setIcon(Theme::icon(Theme::Icon::Dot, m_scrapView->penColor(), 18));
  };
  refreshPen();
  connect(penColor, &QPushButton::clicked, this, [this, refreshPen] {
    const QColor color = QColorDialog::getColor(m_scrapView->penColor(), this, QStringLiteral("画笔颜色"));
    if (color.isValid()) {
      m_scrapView->setPenColor(color);
      refreshPen();
    }
  });
  auto* penWidth = new QComboBox;
  penWidth->setAccessibleName(QStringLiteral("画笔粗细"));
  penWidth->addItem(QStringLiteral("细笔"), 1.0);
  penWidth->addItem(QStringLiteral("中笔"), 3.0);
  penWidth->addItem(QStringLiteral("粗笔"), 6.0);
  penWidth->setCurrentIndex(1);
  connect(penWidth, &QComboBox::currentIndexChanged, this, [this, penWidth] {
    m_scrapView->setPenWidth(penWidth->currentData().toDouble());
  });
  auto* penOptions = new QHBoxLayout;
  penOptions->addWidget(penColor);
  penOptions->addWidget(penWidth, 1);
  drawing->addLayout(penOptions);
  drawing->addStretch();
  toolbox->addTab(drawingTools, QStringLiteral("画笔"));

  auto* selectionTools = new QWidget;
  auto* selection = new QVBoxLayout(selectionTools);
  selection->setContentsMargins(12, 12, 12, 12);
  selection->setSpacing(8);
  auto* selectionHint = mutedLabel(QStringLiteral("在画布上选择一个元素"));
  selection->addWidget(selectionHint);
  auto* transforms = new QGridLayout;
  QList<QPushButton*> editButtons;
  const auto addEdit = [&](const QString& label, auto action) {
    auto* button = new QPushButton(label);
    connect(button, &QPushButton::clicked, this, action);
    const qsizetype position = editButtons.size();
    transforms->addWidget(button, position / 2, position % 2);
    editButtons.append(button);
    return button;
  };
  addEdit(QStringLiteral("放大"), [this] { m_scrapView->scaleSelected(1.1); });
  addEdit(QStringLiteral("缩小"), [this] { m_scrapView->scaleSelected(1 / 1.1); });
  addEdit(QStringLiteral("左转"), [this] { m_scrapView->rotateSelected(-15); });
  addEdit(QStringLiteral("右转"), [this] { m_scrapView->rotateSelected(15); });
  addEdit(QStringLiteral("上移一层"), [this] { m_scrapView->raiseSelected(); });
  addEdit(QStringLiteral("下移一层"), [this] { m_scrapView->lowerSelected(); });
  addEdit(QStringLiteral("置顶"), [this] { m_scrapView->toTop(); });
  addEdit(QStringLiteral("置底"), [this] { m_scrapView->toBottom(); });
  auto* textColor = addEdit(QStringLiteral("文字颜色"), [this] {
    auto* item = m_scrapView->selectedScrapItem();
    if (!item || item->kind() != ScrapItem::Text) { notify(QStringLiteral("请先选中一个文字便签")); return; }
    const QColor color = QColorDialog::getColor(item->textColor(), this, QStringLiteral("文字颜色"));
    if (color.isValid()) m_scrapView->setSelectedTextColor(color);
  });
  auto* fillColor = addEdit(QStringLiteral("便签底色"), [this] {
    auto* item = m_scrapView->selectedScrapItem();
    if (!item || item->kind() != ScrapItem::Text) { notify(QStringLiteral("请先选中一个文字便签")); return; }
    const QColor color = QColorDialog::getColor(item->fillColor(), this, QStringLiteral("便签底色"));
    if (color.isValid()) m_scrapView->setSelectedFillColor(color);
  });
  auto* remove = new QPushButton(QStringLiteral("删除选中"));
  remove->setProperty("role", "danger");
  connect(remove, &QPushButton::clicked, m_scrapView, &ScrapbookView::deleteSelected);
  selection->addLayout(transforms);
  selection->addWidget(remove);
  selection->addStretch();
  toolbox->addTab(selectionTools, QStringLiteral("调整"));
  const auto refreshSelection = [this, editButtons, textColor, fillColor, remove, selectionHint] {
    const auto* item = m_scrapView->selectedScrapItem();
    const bool hasSelection = !m_scrapView->scene()->selectedItems().isEmpty();
    selectionHint->setText(hasSelection ? QStringLiteral("已选中画布元素") : QStringLiteral("在画布上选择一个元素"));
    for (auto* button : editButtons) button->setEnabled(item != nullptr);
    textColor->setEnabled(item && item->kind() == ScrapItem::Text);
    fillColor->setEnabled(item && item->kind() == ScrapItem::Text);
    remove->setEnabled(hasSelection);
  };
  connect(m_scrapView->scene(), &QGraphicsScene::selectionChanged, selectionTools, refreshSelection);
  refreshSelection();

  v->addWidget(bar);
  auto* workspace = new QBoxLayout(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  workspace->setSpacing(compact ? 4 : 12);
  auto* sheet = new QVBoxLayout;
  sheet->setSpacing(7);
  const auto addHistoryButton = [&](const QString& label, const QString& name, bool undo) {
    auto* action = new QAction(label, page);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    auto keys = QKeySequence::keyBindings(undo ? QKeySequence::Undo : QKeySequence::Redo);
    const QKeySequence ctrl(Qt::CTRL | (undo ? Qt::Key_Z : Qt::Key_Y));
    if (!keys.contains(ctrl)) keys.append(ctrl);
    action->setShortcuts(keys);
    action->setEnabled(false);
    page->addAction(action);
    auto* button = new QPushButton(label);
    button->setObjectName(name);
    button->setProperty("role", "secondary");
    button->setEnabled(false);
    actions->insertWidget(undo ? 0 : 1, button);
    connect(button, &QPushButton::clicked, action, &QAction::trigger);
    connect(action, &QAction::triggered, m_scrapView, undo ? &ScrapbookView::undo : &ScrapbookView::redo);
    const auto& history = m_scrapView->history();
    connect(&history, undo ? &QUndoStack::canUndoChanged : &QUndoStack::canRedoChanged,
      button, [button, action](bool available) {
        button->setEnabled(available);
        action->setEnabled(available);
      });
  };
  addHistoryButton(QStringLiteral("撤销"), QStringLiteral("scrapUndo"), true);
  addHistoryButton(QStringLiteral("重做"), QStringLiteral("scrapRedo"), false);
  canvasTools->addStretch();
  auto* scaleModes = new QButtonGroup(page);
  const auto addScale = [&](const QString& label, bool fit) {
    auto* button = new QPushButton(label);
    button->setCheckable(true);
    button->setProperty("role", "secondary");
    scaleModes->addButton(button);
    button->setChecked(fit);
    canvasTools->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this, fit] { m_scrapView->setFitPage(fit); });
    return button;
  };
  addScale(compact ? QStringLiteral("整页") : QStringLiteral("适合窗口"), true);
  auto* actualSize = addScale(QStringLiteral("100%"), false);
  actualSize->setAccessibleName(QStringLiteral("按实际大小显示"));
  connect(toolbox, &QTabWidget::currentChanged, this, [this, toolbox, selectionTools, modes] {
    if (toolbox->currentWidget() == selectionTools && m_scrapView->tool() != ScrapbookView::SelectTool)
      modes->button(ScrapbookView::SelectTool)->click();
  });
  sheet->addLayout(canvasTools);
  sheet->addWidget(m_scrapView, 1);
  workspace->addLayout(sheet, 1);
  if (compact) {
    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("mobileScrapTools"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedHeight(215);
    scroll->setWidget(toolbox);
    QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
    auto* tools = new QPushButton(QStringLiteral("素材与调整"));
    tools->setObjectName(QStringLiteral("mobileToggleScrapTools"));
    tools->setCheckable(true);
    workspace->addWidget(tools);
    workspace->addWidget(scroll);
    scroll->hide();
    connect(tools, &QPushButton::toggled, scroll, &QWidget::setVisible);
    connect(modes, &QButtonGroup::idClicked, tools, [tools](int mode) {
      if (mode == ScrapbookView::PenTool) tools->setChecked(true);
    });
  } else {
    workspace->addWidget(toolbox);
  }
  v->addLayout(workspace, 1);
  m_stack->addWidget(page);
}

void MainWindow::buildExchangePage() {
  m_exchangePage = new ExchangePage;
  m_stack->addWidget(m_exchangePage);
  connect(m_exchangePage, &ExchangePage::unreadChanged, this, &MainWindow::updateThemeIcons);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
  if (FormFactor::compact() && (event->key() == Qt::Key_Back || event->key() == Qt::Key_Escape)) {
    if (m_page == 3 && m_exchangePage->backToShelf()) return;
    if (m_page != 0) {
      switchPage(0);
      return;
    }
  }
  QMainWindow::keyPressEvent(event);
}

void MainWindow::switchPage(int index) {
  if (index < 0 || index >= m_stack->count()) return;
  const bool changed = m_stack->currentIndex() != index;
  m_page = index;
  m_stack->setCurrentIndex(index);
  m_navGroup->button(index)->setChecked(true);
  static const char* titles[] = {"心屿日记", "时间胶囊", "手账工作台", "心灵交换屋"};
  m_pageTitle->setText(QString::fromUtf8(titles[index]));
  m_headerWrite->setVisible(!FormFactor::compact() && (index == 0 || index == 1));
  m_headerWrite->setText(index == 1 ? QStringLiteral("＋ 写一封信") : QStringLiteral("＋ 写一篇"));
  if (changed && FormFactor::compact()) statusBar()->clearMessage();
  if (changed && index == 2) loadScrapbook();
  if (changed) fadeInPage();
}

void MainWindow::refreshEntries() {
  m_entries = Database::instance().listEntries();
  m_viewEntries = m_query.isEmpty() ? m_entries : Database::instance().search(m_query);
  const QDate today = QDate::fromString(Database::instance().today(), Qt::ISODate);
  m_eyebrow->setText(today.toString(QStringLiteral("yyyy 年 M 月 d 日 ")) + weekday(today));
  m_calendar->setToday(today);
  updateCalendarMarks();
  rebuildJournalList();
  rebuildCapsuleList();
  refreshMoodReports(today);
}

void MainWindow::refreshMoodReports(const QDate& today) {
  if (Database::instance().refreshMoodHistory(today, m_moodHistory)) m_reportDate = today;
}

void MainWindow::updateCalendarMarks() {
  QMap<QString, QString> marks;
  for (const DiaryEntry& e : m_entries) {
    const QString emoji = MoodPicker::displayEmoji(e.moodEmoji, e.mood);
    auto it = marks.find(e.date);
    if (it == marks.end() || (it.value().isEmpty() && !emoji.isEmpty()))
      marks.insert(e.date, emoji);
  }
  m_calendar->setMarks(marks);
}

void MainWindow::createEntryItem(QListWidget* list, const DiaryEntry& e, bool capsule) {
  const QString mood = Theme::moodLabel(e.mood);
  QString meta = e.date;
  if (!mood.isEmpty()) meta += QStringLiteral(" · ") + mood;
  QString title = e.title.trimmed();
  if (title.isEmpty()) title = e.isEncryptedCapsule() ? QStringLiteral("加密信件") :
      e.isCapsule() ? QStringLiteral("一封未命名的信") : QStringLiteral("无标题日记");
  if (capsule && !e.unlockOn.isEmpty()) meta += QStringLiteral("  ·  拆信 ") + e.unlockOn;
  const QString preview = capsule || e.isCapsule() ? capsuleStatus(e) : e.preview.simplified();
  auto* item = new QListWidgetItem(title, list);
  item->setData(Qt::UserRole, e.id);
  item->setData(EntryCardDelegate::Meta, meta);
  item->setData(EntryCardDelegate::Preview, preview);
  const QString emoji = MoodPicker::displayEmoji(e.moodEmoji, e.mood);
  item->setData(EntryCardDelegate::Mood, emoji);
  if (capsule) item->setData(EntryCardDelegate::CapsuleState, e.status);
  item->setData(Qt::AccessibleTextRole, title + QStringLiteral("，") + meta + QStringLiteral(" ") + emoji);
}

void MainWindow::rebuildJournalList() {
  m_journalList->clear();
  for (const DiaryEntry& e : m_viewEntries) {
    if (!m_selectedDate.isEmpty() && e.date != m_selectedDate) continue;
    createEntryItem(m_journalList, e, false);
  }
  const bool filtered = !m_selectedDate.isEmpty() || !m_query.isEmpty();
  m_clearFilter->setVisible(filtered);
  m_entriesHeading->setText(m_selectedDate.isEmpty()
    ? QStringLiteral("日记记录") : m_selectedDate + QStringLiteral(" 的日记"));
  const bool empty = m_journalList->count() == 0;
  m_journalList->setVisible(!empty);
  m_journalEmpty->setVisible(empty);
  if (empty) {
    const bool searching = !m_query.isEmpty();
    m_journalEmptyTitle->setText(searching ? QStringLiteral("没有找到日记") :
      (m_selectedDate.isEmpty() ? QStringLiteral("还没有日记") : QStringLiteral("这一天还没有记录")));
    m_journalEmptyCopy->setText(searching ? QStringLiteral("换个关键词，也可以查看全部日记。") :
      QStringLiteral("留下一点今天的事，或记下此刻的心情。"));
    m_journalEmptyAction->setText(searching ? QStringLiteral("查看全部") :
      (m_selectedDate.isEmpty() ? QStringLiteral("写第一篇日记") : QStringLiteral("补记这一天")));
  }
}

void MainWindow::rebuildCapsuleList() {
  m_capsuleList->clear();
  for (const DiaryEntry& e : m_entries)
    if (e.isCapsule()) createEntryItem(m_capsuleList, e, true);
  const int n = m_capsuleList->count();
  m_capsuleList->setVisible(n > 0);
  m_capsuleEmpty->setVisible(n == 0);
  const auto capsuleLabel = FormFactor::compact() ? QStringLiteral("胶囊") : QStringLiteral("时间胶囊");
  m_capsuleNav->setText(n ? QStringLiteral("%1 %2").arg(capsuleLabel).arg(n) : capsuleLabel);
}

void MainWindow::onDateSelected(const QString& date) {
  m_selectedDate = date;
  rebuildJournalList();
}

void MainWindow::onSearchChanged(const QString& text) {
  m_query = text.trimmed();
  m_viewEntries = m_query.isEmpty() ? m_entries : Database::instance().search(m_query);
  rebuildJournalList();
}

void MainWindow::resetJournalFilter() {
  m_selectedDate.clear();
  m_calendar->setSelectedDate(QString());
  const QSignalBlocker block(m_search);
  m_search->clear();
  onSearchChanged(QString());
}

void MainWindow::onWrite() {
  const bool capsule = m_page == 1;
  const QString date = capsule || m_selectedDate.isEmpty() ? Database::instance().today() : m_selectedDate;
  writeEntry(date, capsule);
}

void MainWindow::writeEntry(const QString& date, bool capsule) {
  EditorDialog dlg(this);
  dlg.createNew(date, capsule);
  if (dlg.exec() != QDialog::Accepted || !dlg.saved()) return;
  DiaryEntry e = dlg.result();
  if (!e.isEncryptedCapsule() && Database::instance().createEntry(e).isEmpty()) {
    notify(QStringLiteral("保存失败：") + Database::instance().lastError());
    return;
  }
  notify(e.unlockOn.isEmpty() ? QStringLiteral("日记已保存") : QStringLiteral("信件已封存"));
  refreshEntries();
  if (!e.unlockOn.isEmpty()) {
    Soundscape::instance().play(Soundscape::WaxSeal);
    switchPage(1);
    playStampAnimation();
  }
}

void MainWindow::onOpenJournalItem(QListWidgetItem* item) {
  if (item) openReader(item->data(Qt::UserRole).toString());
}

void MainWindow::onOpenCapsuleItem(QListWidgetItem* item) {
  if (item) openReader(item->data(Qt::UserRole).toString());
}

void MainWindow::openReader(const QString& id) {
  const auto entry = Database::instance().getEntry(id);
  if (entry.id.isEmpty()) return;
  if (entry.isEncryptedCapsule() && !entry.openedAt.isEmpty()) {
    revealCapsule(id);
    return;
  }
  presentReader(entry);
}

void MainWindow::presentReader(const DiaryEntry& e) {
  QDialog dlg(this);
  dlg.setWindowTitle(QStringLiteral("日记"));
  const bool compact = FormFactor::compact();
  dlg.resize(compact ? QSize(width(), height()) : QSize(610, 470));
#ifdef Q_OS_ANDROID
  dlg.setWindowState(Qt::WindowMaximized);
#endif
  auto* v = new QVBoxLayout(&dlg);
  v->setContentsMargins(compact ? QMargins(15, 14, 15, 14) : QMargins(24, 24, 24, 20));
  v->setSpacing(12);

  const QString emoji = MoodPicker::displayEmoji(e.moodEmoji, e.mood);
  auto* readerHeader = new QHBoxLayout;
  auto* meta = new QLabel(e.date + (e.mood.isEmpty() ? QString() : QStringLiteral(" · ") + Theme::moodLabel(e.mood)));
  meta->setObjectName(QStringLiteral("eyebrow"));
  readerHeader->addWidget(meta);
  if (!emoji.isEmpty()) {
    auto* mark = new QLabel(emoji);
    mark->setTextFormat(Qt::PlainText);
    mark->setObjectName(QStringLiteral("moodEmojiLabel"));
    readerHeader->addWidget(mark);
  }
  readerHeader->addStretch();
  v->addLayout(readerHeader);

  auto* title = heading(e.title.isEmpty()
    ? (e.isEncryptedCapsule() ? QStringLiteral("加密信件") :
      e.isCapsule() ? QStringLiteral("一封未命名的信") : QStringLiteral("无标题日记")) : e.title, "dialogTitle");
  title->setWordWrap(true);
  v->addWidget(title);

  auto* footer = new QHBoxLayout;
  const bool sealed = e.isCapsule() && e.status != QStringLiteral("opened");

  if (sealed) {
    auto* env = new EnvelopeWidget;
    env->setStatus(e.status, e.daysLeft, e.unlockOn);
    v->addWidget(env, 1);
    auto* storageHint = mutedLabel(e.isEncryptedCapsule()
      ? QStringLiteral("标题与正文已加密，拆封时从原服务领取密钥。")
      : QStringLiteral("这封旧信沿用云端时间校验。"));
    storageHint->setWordWrap(true);
    v->addWidget(storageHint);

    auto* back = new QPushButton(QStringLiteral("返回"));
    back->setProperty("role", "secondary");
    connect(back, &QPushButton::clicked, &dlg, &QDialog::reject);
    footer->addStretch();
    footer->addWidget(back);
    auto* open = new QPushButton(QStringLiteral("校验云端时间并拆封"));
    open->setObjectName(QStringLiteral("capsuleVerifyTime"));
    open->setProperty("role", "primary");
    connect(open, &QPushButton::clicked, &dlg, &QDialog::accept);
    footer->addWidget(open);
  } else {
    auto* body = new JournalPaper;
    body->setObjectName(QStringLiteral("readerBody"));
    body->setAccessibleName(QStringLiteral("日记正文"));
    body->setReadOnly(true);
    body->setPaper(e.paper);
    body->setPlainText(e.body.isEmpty()
      ? (e.mood.isEmpty() ? QString() : QStringLiteral("这一天留下了「%1」的心情。").arg(Theme::moodLabel(e.mood)))
      : e.body);
    v->addWidget(body, 1);
    if (e.isCapsule()) {
      CapsuleReply storedReply;
      Database::instance().getCapsuleReply(e.id, storedReply);
      auto* reply = new QPushButton;
      reply->setObjectName(QStringLiteral("openCapsuleReply"));
      reply->setProperty("role", "primary");
      const auto updateReplyLabel = [reply](bool exists) {
        reply->setText(exists ? QStringLiteral("查看时光回响") : QStringLiteral("给过去的自己回信"));
      };
      updateReplyLabel(storedReply.revision > 0);
      v->addWidget(reply, 0, Qt::AlignLeft);
      connect(reply, &QPushButton::clicked, &dlg, [&dlg, &e, updateReplyLabel] {
        CapsuleReplyDialog conversation(e, &dlg);
        conversation.exec();
        CapsuleReply saved;
        if (Database::instance().getCapsuleReply(e.id, saved)) updateReplyLabel(saved.revision > 0);
      });
    }

    auto* del = new QPushButton(QStringLiteral("删除"));
    del->setProperty("role", "danger");
    connect(del, &QPushButton::clicked, &dlg, [&] { dlg.done(2); });
    footer->addWidget(del);
    footer->addStretch();
    auto* make = new QPushButton(QStringLiteral("做成手账"));
    make->setProperty("role", "secondary");
    connect(make, &QPushButton::clicked, &dlg, [&] { dlg.done(3); });
    footer->addWidget(make);
    if (e.unlockOn.isEmpty()) {
      auto* edit = new QPushButton(QStringLiteral("编辑日记"));
      edit->setProperty("role", "primary");
      connect(edit, &QPushButton::clicked, &dlg, [&] { dlg.done(4); });
      footer->addWidget(edit);
    }
  }
  v->addLayout(footer);
  if (!compact && Theme::motionEnabled()) {
    dlg.setWindowOpacity(0.65);
    auto* fade = new QPropertyAnimation(&dlg, "windowOpacity", &dlg);
    fade->setDuration(160);
    fade->setEndValue(1.0);
    fade->start(QAbstractAnimation::DeleteWhenStopped);
  }

  const int code = dlg.exec();
  if (code == 2) confirmDelete(e);
  else if (code == 3) openScrapbookFor(e.date);
  else if (code == 4) editEntry(e);
  else if (code == QDialog::Accepted && sealed) revealCapsule(e.id);
}

void MainWindow::editEntry(const DiaryEntry& e) {
  EditorDialog dlg(this);
  dlg.editExisting(e);
  if (dlg.exec() != QDialog::Accepted || !dlg.saved()) return;
  const DiaryEntry r = dlg.result();
  if (!Database::instance().updateEntry(r)) {
    notify(QStringLiteral("保存失败：") + Database::instance().lastError());
    return;
  }
  notify(QStringLiteral("日记已保存"));
  refreshEntries();
}

void MainWindow::confirmDelete(const DiaryEntry& e) {
  if (QMessageBox::question(this, QStringLiteral("删除"), QStringLiteral("删除这篇记录？删除后无法恢复。"))
      != QMessageBox::Yes) return;
  if (!Database::instance().deleteEntry(e.id, e.revision)) { notify(QStringLiteral("删除失败")); return; }
  notify(QStringLiteral("记录已删除"));
  refreshEntries();
}

void MainWindow::revealCapsule(const QString& id) {
  if (m_openingCapsules.contains(id)) return;
  const auto stored = Database::instance().getEntry(id);
  if (!stored.isCapsule()) return;
  m_openingCapsules.insert(id);

  if (stored.isEncryptedCapsule()) {
    notify(QStringLiteral("正在向原服务校验时间并领取密钥…"));
    capsule::release(stored, this, [this, id, envelope = stored.capsuleEnvelope]
        (std::optional<capsule::OpenedLetter> letter, const QString& error) {
      m_openingCapsules.remove(id);
      if (!letter) {
        notify(error);
        return;
      }
      auto& database = Database::instance();
      auto entry = database.getEntry(id);
      if (entry.capsuleEnvelope != envelope) return;
      if (entry.openedAt.isEmpty()) {
        if (!database.openCapsule(id, letter->verifiedUtc, envelope)) {
          notify(QStringLiteral("本机未能更新拆封状态，原始信件已保留。"));
          return;
        }
        entry = database.getEntry(id);
        if (entry.capsuleEnvelope != envelope) return;
        refreshEntries();
      }
      entry.title = letter->title;
      entry.body = letter->body;
      presentReader(entry);
    });
    return;
  }

  notify(QStringLiteral("正在校验云端时间…"));
  ApiClient::instance().request("GET", QStringLiteral("/api/v1/time"), {}, this,
    [this, id](const ApiClient::Reply& reply) {
      m_openingCapsules.remove(id);
      const auto utcMs = reply.data.value(QStringLiteral("utcMs")).toInteger();
      if (!reply.ok() || utcMs <= 0) {
        notify(QStringLiteral("云端时间校验失败，信件仍保持封存。"));
        return;
      }
      auto& database = Database::instance();
      const auto verified = QDateTime::fromMSecsSinceEpoch(utcMs, QTimeZone::utc());
      if (!database.openCapsule(id, verified)) {
        notify(QStringLiteral("这封信还没到拆封日，或已在另一个窗口处理。"));
        return;
      }
      notify(QStringLiteral("云端时间校验通过，信件已拆开。"));
      refreshEntries();
      openReader(id);
    }, false);
}

void MainWindow::openScrapbookFor(const QString& date) {
  m_scrapDate->setDate(QDate::fromString(date, Qt::ISODate));
  switchPage(2);
}

void MainWindow::loadScrapbook() {
  const QString date = m_scrapDate->date().toString(QStringLiteral("yyyy-MM-dd"));
  const DiaryEntry e = Database::instance().firstEntryOn(date);
  if (e.id.isEmpty() || e.scrapbookJson.isEmpty()) { m_scrapView->clearCanvas(); return; }
  const QJsonDocument doc = QJsonDocument::fromJson(e.scrapbookJson.toUtf8());
  if (doc.isArray()) m_scrapView->fromJson(doc.array());
  else m_scrapView->clearCanvas();
}

void MainWindow::saveScrapbook() {
  const QString date = m_scrapDate->date().toString(QStringLiteral("yyyy-MM-dd"));
  const QJsonDocument doc(m_scrapView->toJson());
  const QString json = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
  if (!Database::instance().saveScrapbookForDate(date, json)) {
    notify(QStringLiteral("保存失败"));
    return;
  }
  notify(QStringLiteral("手账已保存到 ") + date);
  refreshEntries();
}

void MainWindow::exportScrapbook() {
  const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出图片"),
    QStringLiteral("scrapbook.png"), QStringLiteral("PNG 图片 (*.png)"));
  if (path.isEmpty()) return;
  if (m_scrapView->exportPng(path)) notify(QStringLiteral("已导出到 ") + path);
  else notify(QStringLiteral("导出失败"));
}

void MainWindow::addScrapText() {
  bool ok = false;
  const QString text = QInputDialog::getMultiLineText(this, QStringLiteral("文字便签"),
    QStringLiteral("输入便签内容"), QString(), &ok);
  if (!ok || text.trimmed().isEmpty()) return;
  m_scrapView->addTextNote(text);
}

void MainWindow::importScrapImage() {
  const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("导入图片"), QString(),
    QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
  if (path.isEmpty()) return;
  m_scrapView->addImage(path, m_frameCombo->currentData().toString());
}

void MainWindow::onThemeChanged(int index) {
  const QString key = m_themePicker->itemData(index).toString();
  if (!Theme::palettes().contains(key) || key == Theme::key()) return;
  applyTheme(key, Theme::motionEnabled());
  QSettings().setValue(QStringLiteral("appearance/theme"), key);
}

void MainWindow::applyTheme(const QString& key, bool animate) {
  Theme::setCurrent(key);
  m_hero->setTheme(Theme::key(), animate && m_hero->isVisible());
  qApp->setStyleSheet(Theme::stylesheet());
  updateThemeIcons();
  m_calendar->update();
  m_journalList->viewport()->update();
  m_capsuleList->viewport()->update();
  m_scrapView->viewport()->update();
}

void MainWindow::updateThemeIcons() {
  const auto& pal = Theme::current();
  if (m_brandIcon)
    m_brandIcon->setPixmap(Theme::icon(Theme::Icon::Book, pal.accent, 25).pixmap(QSize(25, 25), devicePixelRatioF()));
  if (m_localDot)
    m_localDot->setPixmap(Theme::icon(Theme::Icon::Dot, pal.accent, 11).pixmap(QSize(11, 11), devicePixelRatioF()));
  const Theme::Icon marks[] = {Theme::Icon::Journal, Theme::Icon::Letter, Theme::Icon::Scrapbook, Theme::Icon::Exchange};
  for (int i = 0; i < 4; ++i) m_navGroup->button(i)->setIcon(Theme::icon(marks[i], pal.navInk, 19));
  auto* exchange = m_navGroup->button(3);
  const bool unread = m_exchangePage->hasUnread();
  exchange->setAccessibleDescription(unread ? QStringLiteral("有未读交换日记") : QString());
  if (unread) {
    auto pixmap = exchange->icon().pixmap(QSize(19, 19), devicePixelRatioF());
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#b44d44"));
    painter.drawEllipse(QRectF(13, 0, 6, 6));
    painter.end();
    exchange->setIcon(QIcon(pixmap));
  }
  auto* search = m_search->findChild<QAction*>(QStringLiteral("searchIcon"));
  if (search) search->setIcon(Theme::icon(Theme::Icon::Search, pal.muted, 18));
}

void MainWindow::notify(const QString& msg) { statusBar()->showMessage(msg, 4000); }

void MainWindow::fadeInPage() {
  if (m_pageAnim) { m_pageAnim->stop(); m_pageAnim->deleteLater(); m_pageAnim = nullptr; }
  if (m_animatingPage) m_animatingPage->setGraphicsEffect(nullptr);
  m_animatingPage = nullptr;
  if (!isVisible() || !Theme::motionEnabled()) return;
  QWidget* page = m_stack->currentWidget();
  m_animatingPage = page;
  auto* effect = new QGraphicsOpacityEffect(page);
  effect->setOpacity(0.72);
  page->setGraphicsEffect(effect);
  auto* anim = new QPropertyAnimation(effect, "opacity", this);
  anim->setStartValue(0.72);
  anim->setEndValue(1.0);
  anim->setDuration(170);
  anim->setEasingCurve(QEasingCurve::OutCubic);
  m_pageAnim = anim;
  connect(anim, &QPropertyAnimation::finished, this, [this, page] {
    page->setGraphicsEffect(nullptr);
    m_animatingPage = nullptr;
    if (m_pageAnim) { m_pageAnim->deleteLater(); m_pageAnim = nullptr; }
  });
  anim->start();
}

void MainWindow::playStampAnimation() {
  if (!Theme::motionEnabled()) return;
  auto* overlay = new QLabel(QStringLiteral("❦"), this);
  overlay->setAlignment(Qt::AlignCenter);
  overlay->setStyleSheet(QStringLiteral("background:transparent; color:%1;")
                           .arg(Theme::current().stampInk.name()));
  QFont f = overlay->font();
  f.setPointSize(76);
  overlay->setFont(f);
  overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
  overlay->setAttribute(Qt::WA_NoSystemBackground);
  const int s = 160;
  const QRect target((width() - s) / 2, (height() - s) / 2, s, s);
  const QRect start((width() - s * 2) / 2, (height() - s * 2) / 2, s * 2, s * 2);
  overlay->setGeometry(start);
  overlay->show();
  overlay->raise();

  auto* effect = new QGraphicsOpacityEffect(overlay);
  effect->setOpacity(0.0);
  overlay->setGraphicsEffect(effect);

  auto* geo = new QPropertyAnimation(overlay, "geometry", this);
  geo->setStartValue(start);
  geo->setEndValue(target);
  geo->setDuration(320);
  geo->setEasingCurve(QEasingCurve::OutBack);

  auto* fade = new QPropertyAnimation(effect, "opacity", this);
  fade->setStartValue(0.0);
  fade->setKeyValueAt(0.18, 1.0);
  fade->setKeyValueAt(0.72, 1.0);
  fade->setEndValue(0.0);
  fade->setDuration(1500);

  geo->start(QAbstractAnimation::DeleteWhenStopped);
  fade->start(QAbstractAnimation::DeleteWhenStopped);
  connect(fade, &QPropertyAnimation::finished, overlay, &QObject::deleteLater);
}

void MainWindow::runScreenshots(const QString& dir) {
  m_shotDir = dir;
  QDir().mkpath(dir);
  m_shotTheme = 0;
  m_shotPage = 0;
  seedTestData();
  refreshEntries();
  nextShot();
}

void MainWindow::nextShot() {
  if (m_shotTheme >= Theme::themeKeys().size()) {
    cleanupTestData();
    refreshEntries();
    qApp->quit();
    return;
  }
  const QString key = Theme::themeKeys()[m_shotTheme];
  applyTheme(key, false);
  {
    const QSignalBlocker block(m_themePicker);
    m_themePicker->setCurrentIndex(m_themePicker->findData(key));
  }

  if (m_shotPage == 2)
    m_scrapDate->setDate(QDate::fromString(m_testScrapDate, Qt::ISODate));

  switchPage(m_shotPage);

  QTimer::singleShot(360, this, [this] {
    const QString key = Theme::themeKeys()[m_shotTheme];
    static const char* pageNames[] = {"journal", "capsule", "scrapbook", "exchange"};
    const QString name = QStringLiteral("%1_%2.png").arg(key, QString::fromUtf8(pageNames[m_shotPage]));
    grab().save(QDir(m_shotDir).filePath(name));
    m_shotPage++;
    if (m_shotPage >= 4) { m_shotPage = 0; m_shotTheme++; }
    nextShot();
  });
}

void MainWindow::seedTestData() {
  Database& db = Database::instance();
  const QDate todayD = QDate::fromString(db.today(), Qt::ISODate);
  const QStringList moods = {"🌿", "😄", "🤓", "✨", "😴"};
  const QStringList titles = {"公园散步", "和朋友吃午饭", "读完一本书", "周末出游计划", "早点休息"};
  for (int i = 0; i < 5; ++i) {
    DiaryEntry e;
    e.date = todayD.addDays(-(i + 1)).toString(QStringLiteral("yyyy-MM-dd"));
    e.title = titles[i];
    e.body = QStringLiteral("一条日记示例。");
    e.moodEmoji = moods[i];
    const QString id = db.createEntry(e);
    if (!id.isEmpty()) m_testIds.append(id);
  }
  // 未来胶囊（未拆封）
  DiaryEntry cap;
  cap.date = db.today();
  cap.title = QStringLiteral("写给未来的自己");
  cap.body = QStringLiteral("这封信还没到拆封的日子，先让它在饼干盒里慢慢烘焙。");
  cap.mood = QStringLiteral("hopeful");
  cap.unlockOn = todayD.addDays(30).toString(QStringLiteral("yyyy-MM-dd"));
  const QString capId = db.createEntry(cap);
  if (!capId.isEmpty()) m_testIds.append(capId);
  // 测试手账（独立日期，带贴纸 + 文字便签）
  m_testScrapDate = todayD.addDays(-10).toString(QStringLiteral("yyyy-MM-dd"));
  const QString json = QStringLiteral(
    "[{\"type\":\"sticker\",\"kind\":\"star\",\"x\":110,\"y\":80,\"scale\":1.2,\"rotation\":0,\"z\":1},"
    "{\"type\":\"sticker\",\"kind\":\"heart\",\"x\":220,\"y\":80,\"scale\":1.3,\"rotation\":0,\"z\":2},"
    "{\"type\":\"sticker\",\"kind\":\"moon\",\"x\":165,\"y\":160,\"scale\":1.1,\"rotation\":0,\"z\":3},"
    "{\"type\":\"sticker\",\"kind\":\"tape-stripe\",\"x\":70,\"y\":240,\"scale\":1.4,\"rotation\":-15,\"z\":4},"
    "{\"type\":\"text\",\"text\":\"周末散步小记\",\"font\":\"SimSun\",\"fontSize\":16,\"color\":\"#4A2E1B\",\"bg\":\"#FFFDF9\",\"x\":220,\"y\":250,\"scale\":1,\"rotation\":0,\"z\":5},"
    "{\"type\":\"stroke\",\"color\":\"#C87D44\",\"width\":4,\"x\":0,\"y\":0,\"z\":6,\"points\":[{\"x\":90,\"y\":310},{\"x\":130,\"y\":330},{\"x\":170,\"y\":310},{\"x\":210,\"y\":330}]}]");
  db.saveScrapbookForDate(m_testScrapDate, json);
  const DiaryEntry se = db.firstEntryOn(m_testScrapDate);
  if (!se.id.isEmpty()) m_testIds.append(se.id);
}

void MainWindow::cleanupTestData() {
  Database& db = Database::instance();
  for (const QString& id : m_testIds) {
    const DiaryEntry e = db.getEntry(id);
    if (!e.id.isEmpty()) db.deleteEntry(id, e.revision);
  }
  m_testIds.clear();
}
