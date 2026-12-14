#pragma once

#include <QStyledItemDelegate>

class EntryCardDelegate : public QStyledItemDelegate {
public:
  enum Role { Meta = Qt::UserRole + 1, Preview, Mood, CapsuleState };
  explicit EntryCardDelegate(QObject* parent = nullptr);
  QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override;
  void paint(QPainter*, const QStyleOptionViewItem&, const QModelIndex&) const override;
};
