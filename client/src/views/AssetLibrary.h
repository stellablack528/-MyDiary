#pragma once
#include <QDialog>
#include <QList>
#include <QPixmap>
#include <QString>

class QListWidget;
class QListWidgetItem;
class QLabel;

// 玩家上传素材元数据（持久化在 data/stamps/library.json）
struct UserAsset {
  QString id;
  QString name;
  QString category;
  QString file;   // stamps 目录下的文件名
};

// 对话框选中结果
struct AssetPick {
  enum Kind { OfficialSticker, UserImage };
  Kind kind = OfficialSticker;
  QString stickerKind;  // OfficialSticker：贴纸 kind
  QString imagePath;    // UserImage：绝对路径
};

// 素材库 IO + 官方素材清单
class AssetLibrary {
public:
  static QString stampsDir();
  static QString manifestPath();

  static QList<UserAsset> loadUserAssets();
  static bool addUserAsset(const QString& name, const QPixmap& pm, UserAsset* out = nullptr);
  static bool removeUserAsset(const QString& id);

  // 官方素材清单
  struct Official { QString kind; QString name; QString category; };
  static QList<Official> officialAssets();

  // 官方贴纸/胶带缩略图
  static QPixmap officialIcon(const QString& kind);
};

class AssetLibraryDialog : public QDialog {
  Q_OBJECT
public:
  explicit AssetLibraryDialog(QWidget* parent = nullptr);
  AssetPick result() const { return m_pick; }

private slots:
  void onItemDoubleClicked(QListWidgetItem* item);
  void onUpload();
  void onRemove();
  void onAccept();

private:
  void populate();
  QListWidget* m_grid;
  QLabel* m_hint;
  QString m_category;
  AssetPick m_pick;
};
