#pragma once

#include <QImage>
#include <QString>

struct EchoPanel {
  QString label;
  QString date;
  QString mood;
  QString title;
  QString body;
};

namespace TimeEchoPoster {
QImage render(const EchoPanel& original, const EchoPanel& reply);
bool save(const QImage& poster, const QString& path);
}
