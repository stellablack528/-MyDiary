#include "AssetLibrary.h"
#include "../platform/FormFactor.h"
#include <QFrame>
#include "../database/Database.h"
#include <QButtonGroup>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMap>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QUuid>
#include <QVBoxLayout>

namespace {
const QMap<QString, QColor> kStickerColor = {
  {"moon", QColor("#c9a227")}, {"star", QColor("#e0a96d")}, {"flower", QColor("#c78576")},
  {"heart", QColor("#d98a5f")}, {"coffee", QColor("#a97c50")}, {"bandaid", QColor("#7c95ae")},
  {"envelope", QColor("#9d4c2f")}, {"sun", QColor("#cf9751")},
};
const QMap<QString, QString> kStickerSymbol = {
  {"moon", QStringLiteral("☾")}, {"star", QStringLiteral("★")}, {"flower", QStringLiteral("✿")},
  {"heart", QStringLiteral("♥")}, {"coffee", QStringLiteral("☕")}, {"bandaid", QStringLiteral("✚")},
  {"envelope", QStringLiteral("✉")}, {"sun", QStringLiteral("☀")},
};
}

QString AssetLibrary::stampsDir() {
  return Database::defaultDataDir() + QStringLiteral("/stamps");
}

QString AssetLibrary::manifestPath() {
  return stampsDir() + QStringLiteral("/library.json");
}

QList<UserAsset> AssetLibrary::loadUserAssets() {
  QList<UserAsset> out;
  QFile f(manifestPath());
  if (!f.open(QIODevice::ReadOnly)) return out;
  const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
  f.close();
  const QJsonArray arr = doc.array();
  for (const QJsonValue& v : arr) {
    const QJsonObject o = v.toObject();
    out.append({o["id"].toString(), o["name"].toString(), o["category"].toString(), o["file"].toString()});
  }
  return out;
}

bool AssetLibrary::addUserAsset(const QString& name, const QPixmap& pm, UserAsset* out) {
  QDir dir(stampsDir());
  if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) return false;
  const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  const QString file = id + QStringLiteral(".png");
  if (!pm.save(dir.filePath(file), "PNG")) return false;
  const UserAsset a{id, name, QStringLiteral("我的素材"), file};
  QList<UserAsset> all = loadUserAssets();
  all.append(a);
  QJsonArray arr;
  for (const UserAsset& a2 : all) {
    QJsonObject o;
    o["id"] = a2.id; o["name"] = a2.name; o["category"] = a2.category; o["file"] = a2.file;
    arr.append(o);
  }
  QFile f(manifestPath());
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
  f.close();
  if (out) *out = a;
  return true;
}

bool AssetLibrary::removeUserAsset(const QString& id) {
  QList<UserAsset> all = loadUserAssets();
  QString fileToRemove;
  QList<UserAsset> kept;
  for (const UserAsset& a : all) {
    if (a.id == id) fileToRemove = a.file;
    else kept.append(a);
  }
  QJsonArray arr;
  for (const UserAsset& a : kept) {
    QJsonObject o;
    o["id"] = a.id; o["name"] = a.name; o["category"] = a.category; o["file"] = a.file;
    arr.append(o);
  }
  QFile f(manifestPath());
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
  f.close();
  if (!fileToRemove.isEmpty()) QFile::remove(QDir(stampsDir()).filePath(fileToRemove));
  return true;
}

QList<AssetLibrary::Official> AssetLibrary::officialAssets() {
  return {
    {"moon", QStringLiteral("月亮"), QStringLiteral("官方贴纸")},
    {"star", QStringLiteral("星星"), QStringLiteral("官方贴纸")},
    {"flower", QStringLiteral("花朵"), QStringLiteral("官方贴纸")},
    {"heart", QStringLiteral("爱心"), QStringLiteral("官方贴纸")},
    {"coffee", QStringLiteral("咖啡"), QStringLiteral("官方贴纸")},
    {"bandaid", QStringLiteral("创可贴"), QStringLiteral("官方贴纸")},
    {"envelope", QStringLiteral("信封"), QStringLiteral("官方贴纸")},
    {"sun", QStringLiteral("太阳"), QStringLiteral("官方贴纸")},
    {"tape-stripe", QStringLiteral("胶带·条纹"), QStringLiteral("官方胶带")},
    {"tape-dots", QStringLiteral("胶带·波点"), QStringLiteral("官方胶带")},
    {"tape-grid", QStringLiteral("胶带·格纹"), QStringLiteral("官方胶带")},
  };
}

QPixmap AssetLibrary::officialIcon(const QString& kind) {
  QPixmap pm(72, 72);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  if (kind.startsWith(QStringLiteral("tape"))) {
    QColor base("#e8c9b5");
    if (kind == QStringLiteral("tape-dots")) base = QColor("#d6c9e0");
    else if (kind == QStringLiteral("tape-grid")) base = QColor("#c9d8c0");
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(base.red(), base.green(), base.blue(), 200));
    p.drawRoundedRect(8, 26, 56, 20, 6, 6);
    if (kind == QStringLiteral("tape-stripe")) {
      p.setPen(QPen(QColor(255, 255, 255, 160), 2));
      for (qreal x = 10; x < 64; x += 10) p.drawLine(QPointF(x, 26), QPointF(x - 8, 46));
    } else if (kind == QStringLiteral("tape-dots")) {
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(255, 255, 255, 180));
      for (qreal x = 14; x < 64; x += 12)
        for (qreal y = 30; y < 46; y += 10) p.drawEllipse(QPointF(x, y), 2, 2);
    } else {
      p.setPen(QPen(QColor(255, 255, 255, 140), 1));
      p.drawLine(QPointF(8, 36), QPointF(64, 36));
    }
    return pm;
  }
  const QColor c = kStickerColor.value(kind, QColor("#e0a96d"));
  p.setPen(QPen(c, 1.2));
  p.setBrush(QColor(c.red(), c.green(), c.blue(), 70));
  p.drawEllipse(6, 6, 60, 60);
  QFont f(QStringLiteral("Segoe UI Symbol"));
  f.setPointSize(22);
  p.setFont(f);
  p.setPen(c);
  p.drawText(QRect(0, 0, 72, 72), Qt::AlignCenter, kStickerSymbol.value(kind, QStringLiteral("★")));
  return pm;
}

// ---------------------------------------------------------------------------
// AssetLibraryDialog
// ---------------------------------------------------------------------------

AssetLibraryDialog::AssetLibraryDialog(QWidget* parent) : QDialog(parent) {
  const bool compact = FormFactor::compact();
  setWindowTitle(QStringLiteral("素材库"));
  resize(compact && parent ? parent->size() : QSize(690, 475));
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(compact ? QMargins(12, 12, 12, 12) : QMargins(22, 20, 22, 19));
  root->setSpacing(13);
  auto* title = new QLabel(QStringLiteral("素材库"));
  title->setObjectName(QStringLiteral("dialogTitle"));
  root->addWidget(title);
  auto* content = new QBoxLayout(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  content->setSpacing(13);
  root->addLayout(content, 1);

  auto* categories = new QFrame;
  categories->setProperty("panel", true);
  auto* left = new QVBoxLayout(categories);
  auto* categoryButtons = compact ? new QHBoxLayout : nullptr;
  if (categoryButtons) left->addLayout(categoryButtons);
  left->setContentsMargins(9, 9, 9, 9);
  left->setSpacing(7);
  auto* grp = new QButtonGroup(this);
  grp->setExclusive(true);
  const QStringList cats = {QStringLiteral("官方贴纸"), QStringLiteral("官方胶带"), QStringLiteral("我的素材")};
  for (const QString& c : cats) {
    auto* b = new QPushButton(c);
    b->setCheckable(true);
    b->setProperty("role", "secondary");
    grp->addButton(b);
    if (categoryButtons) categoryButtons->addWidget(b);
    else left->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, c] { m_category = c; populate(); });
  }
  grp->buttons().first()->setChecked(true);
  m_category = cats.first();
  left->addStretch();
  auto* up = new QPushButton(QStringLiteral("＋ 上传素材"));
  connect(up, &QPushButton::clicked, this, &AssetLibraryDialog::onUpload);
  left->addWidget(up);
  auto* rm = new QPushButton(QStringLiteral("删除选中"));
  rm->setProperty("role", "danger");
  connect(rm, &QPushButton::clicked, this, &AssetLibraryDialog::onRemove);
  left->addWidget(rm);
  content->addWidget(categories);

  auto* right = new QVBoxLayout;
  m_grid = new QListWidget;
  m_grid->setObjectName(QStringLiteral("assetGrid"));
  m_grid->setAccessibleName(QStringLiteral("素材列表"));
  m_grid->setViewMode(QListWidget::IconMode);
  m_grid->setIconSize(QSize(58, 58));
  m_grid->setGridSize(QSize(110, 94));
  m_grid->setResizeMode(QListWidget::Adjust);
  m_grid->setMovement(QListWidget::Static);
  m_grid->setSpacing(5);
  connect(m_grid, &QListWidget::itemActivated, this, &AssetLibraryDialog::onItemDoubleClicked);
  right->addWidget(m_grid, 1);
  m_hint = new QLabel(QStringLiteral("双击素材添加到画布"));
  m_hint->setProperty("muted", true);
  m_hint->setWordWrap(true);
  auto* footer = new QHBoxLayout;
  footer->addWidget(m_hint, 1);
  auto* ok = new QPushButton(QStringLiteral("添加到画布"));
  ok->setProperty("role", "primary");
  connect(ok, &QPushButton::clicked, this, &AssetLibraryDialog::onAccept);
  footer->addWidget(ok);
  right->addLayout(footer);
  content->addLayout(right, 1);
  populate();
}

void AssetLibraryDialog::populate() {
  m_grid->clear();
  if (m_category == QStringLiteral("官方贴纸") || m_category == QStringLiteral("官方胶带")) {
    for (const AssetLibrary::Official& o : AssetLibrary::officialAssets()) {
      if (o.category != m_category) continue;
      auto* item = new QListWidgetItem(AssetLibrary::officialIcon(o.kind), o.name);
      item->setData(Qt::UserRole, o.kind);
      item->setData(Qt::UserRole + 1, QStringLiteral("official"));
      m_grid->addItem(item);
    }
    m_hint->setText(QStringLiteral("双击素材添加到画布"));
  } else {
    const QList<UserAsset> all = AssetLibrary::loadUserAssets();
    for (const UserAsset& u : all) {
      QPixmap pm(QDir(AssetLibrary::stampsDir()).filePath(u.file));
      if (pm.isNull()) pm = QPixmap(72, 72);
      auto* item = new QListWidgetItem(
        QIcon(pm.scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation)), u.name);
      item->setData(Qt::UserRole, QDir(AssetLibrary::stampsDir()).filePath(u.file));
      item->setData(Qt::UserRole + 1, QStringLiteral("user"));
      item->setData(Qt::UserRole + 2, u.id);
      m_grid->addItem(item);
    }
    m_hint->setText(all.isEmpty()
      ? QStringLiteral("还没有上传素材，点左下角「＋ 上传素材」")
      : QStringLiteral("双击素材添加到画布"));
  }
}

void AssetLibraryDialog::onItemDoubleClicked(QListWidgetItem* item) {
  if (!item) return;
  const QString tag = item->data(Qt::UserRole + 1).toString();
  if (tag == QStringLiteral("official")) {
    m_pick.kind = AssetPick::OfficialSticker;
    m_pick.stickerKind = item->data(Qt::UserRole).toString();
    m_pick.imagePath.clear();
  } else {
    m_pick.kind = AssetPick::UserImage;
    m_pick.imagePath = item->data(Qt::UserRole).toString();
    m_pick.stickerKind.clear();
  }
  accept();
}

void AssetLibraryDialog::onAccept() {
  QListWidgetItem* item = m_grid->currentItem();
  if (!item) { m_hint->setText(QStringLiteral("请先选中一个素材")); return; }
  onItemDoubleClicked(item);
}

void AssetLibraryDialog::onUpload() {
  const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择图片"), QString(),
    QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
  if (path.isEmpty()) return;
  QPixmap pm(path);
  if (pm.isNull()) {
    QMessageBox::warning(this, QStringLiteral("素材库"), QStringLiteral("无法读取该图片"));
    return;
  }
  bool ok = false;
  const QString name = QInputDialog::getText(this, QStringLiteral("命名素材"),
    QStringLiteral("给素材起个名字"), QLineEdit::Normal, QStringLiteral("我的素材"), &ok);
  if (!ok || name.trimmed().isEmpty()) return;
  UserAsset out;
  if (!AssetLibrary::addUserAsset(name.trimmed(), pm, &out)) {
    QMessageBox::warning(this, QStringLiteral("素材库"), QStringLiteral("保存失败"));
    return;
  }
  m_category = QStringLiteral("我的素材");
  for (auto* b : findChildren<QPushButton*>())
    if (b->text() == QStringLiteral("我的素材")) b->setChecked(true);
  populate();
}

void AssetLibraryDialog::onRemove() {
  QListWidgetItem* item = m_grid->currentItem();
  if (!item) return;
  const QString tag = item->data(Qt::UserRole + 1).toString();
  if (tag != QStringLiteral("user")) {
    QMessageBox::information(this, QStringLiteral("素材库"), QStringLiteral("只能删除自己上传的素材"));
    return;
  }
  const QString id = item->data(Qt::UserRole + 2).toString();
  if (QMessageBox::question(this, QStringLiteral("删除"), QStringLiteral("删除这个素材？"))
      != QMessageBox::Yes) return;
  AssetLibrary::removeUserAsset(id);
  populate();
}
