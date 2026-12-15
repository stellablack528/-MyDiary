#include <QApplication>
#include <QIcon>
#include <QSettings>
#include <QSqlDatabase>
#include <QTemporaryDir>
#include <optional>
#include "MainWindow.h"
#include "Theme.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("心屿日记"));
  app.setApplicationDisplayName(QStringLiteral("心屿日记 SoulHarbor"));
  app.setOrganizationName(QStringLiteral("SoulHarbor"));
  app.setStyle(QStringLiteral("Fusion"));
  app.setWindowIcon(QIcon(QStringLiteral(":/diary/soulharbor.ico")));

  const QStringList args = app.arguments();
  const int idx = args.indexOf(QStringLiteral("--screenshot"));
  std::optional<QTemporaryDir> sampleData;
  if (idx >= 0) {
    sampleData.emplace();
    if (!sampleData->isValid()) return 1;
    qputenv("SOUL_HARBOR_DATA", sampleData->path().toLocal8Bit());
  }
  Theme::setCurrent(QSettings().value(QStringLiteral("appearance/theme"), QStringLiteral("botanical")).toString());
  app.setStyleSheet(Theme::stylesheet());

  MainWindow window;
#ifdef Q_OS_ANDROID
  window.showMaximized();
#else
  window.show();
#endif

  if (idx >= 0) {
    const QString dir = (idx + 1 < args.size()) ? args[idx + 1] : QStringLiteral(".");
    window.runScreenshots(dir);
  }

  const int exitCode = app.exec();
  if (sampleData) QSqlDatabase::database().close();
  return exitCode;
}
