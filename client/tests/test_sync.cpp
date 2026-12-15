#include "../src/database/Database.h"
#include "../src/network/ApiClient.h"
#include "../src/network/ExchangeSocket.h"
#include "../src/network/SyncWorker.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSettings>
#include <QSqlQuery>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTimer>
#include <optional>

namespace {
const QString exchange = QStringLiteral("/api/v1/exchange");

void require(bool condition, const char* what) {
  if (!condition) qFatal("Exchange sync test: %s", what);
}

void waitFor(const std::function<bool()>& ready, const char* what, int timeout = 9000) {
  QElapsedTimer time;
  time.start();
  while (!ready() && time.elapsed() < timeout) {
    QEventLoop loop;
    QTimer::singleShot(20, &loop, &QEventLoop::quit);
    loop.exec();
  }
  require(ready(), what);
}

ApiClient::Reply call(const QString& path, const QJsonObject& data = {}) {
  auto& api = ApiClient::instance();
  std::optional<ApiClient::Reply> result;
  QEventLoop loop;
  api.request(data.isEmpty() ? "GET" : "POST", path, data, &loop, [&](const ApiClient::Reply& reply) {
    result = reply;
    loop.quit();
  }, path != "/api/v1/time");
  if (!result) loop.exec();
  return *result;
}

void guest(ApiClient& api, int slot) {
  api.selectProfile(slot);
  std::optional<ApiClient::Reply> result;
  QEventLoop loop;
  api.ensureGuest(&loop, [&](const auto& reply) { result = reply; loop.quit(); });
  if (!result) loop.exec();
  require(result->ok() && api.signedIn(), "prepare guest");
}

void openDatabase() {
  require(Database::instance().open(Database::defaultDataDir()), "open local SQLite");
}

int childStage(const QString& stage, const QString& book) {
  openDatabase();
  require(ApiClient::instance().signedIn() && ApiClient::instance().profile() == 0, "restore guest A");
  SyncWorker worker(ApiClient::instance());
  if (stage == "--queue") {
    require(worker.enqueue(book, false, {{"body", "offline diary"}}), "write diary to local outbox");
    require(!worker.enqueue(book, false, {{"body", "another same-turn diary"}}), "reserve one pending turn");
    require(worker.enqueue(book, true, {{"bookId", book}, {"body", "offline note"}, {"color", "sage"}}),
      "write sticky note to local outbox");
    waitFor([&] {
      const auto items = worker.items(book);
      return items.size() == 2 && items.first().revision >= 2 && items.first().state == "pending" &&
        items.first().nextAttempt > 0;
    }, "failed request persists retry state");
  } else {
    require(worker.items(book).size() == 2, "both records survive client restart");
    ExchangeSocket socket(ApiClient::instance());
    QObject::connect(&socket, &ExchangeSocket::availabilityChanged, &worker,
                     [&](bool connected) { if (connected) worker.networkRestored(); });
    waitFor([&] {
      const auto items = worker.items(book);
      return items.size() == 2 && items[0].state == "sent" && items[1].state == "sent";
    }, "duplicate acknowledgement and subsequent note both synchronize");
    const auto feed = call(exchange + "/" + book + "/messages");
    require(feed.ok(), "request incremental history after resume");
    for (const auto& value : feed.data.value("messages").toArray()) {
      const auto message = value.toObject();
      if (message.value("mine").toBool())
        worker.observe(book, message.value("operationId").toString(), message.value("id").toInteger());
    }
    require(worker.items(book).isEmpty(), "authoritative history reconciles the outbox");
  }
  return 0;
}
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  app.setApplicationName("SoulHarbor Sync Test");
  app.setOrganizationName("SoulHarbor QA");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  const auto args = app.arguments();
  if (args.size() == 4) {
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, args[3]);
    return childStage(args[1], args[2]);
  }
  require(args.size() == 2, "pass the Drogon server executable");
  QTemporaryDir sandbox;
  require(sandbox.isValid(), "temporary test directory");
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, sandbox.path());
  qputenv("SOUL_HARBOR_DATA", sandbox.filePath("client").toUtf8());

  QTcpServer picker;
  require(picker.listen(QHostAddress::LocalHost, 0), "reserve a loopback port");
  const auto port = picker.serverPort();
  picker.close();
  qputenv("SOUL_HARBOR_SERVER_URL", QStringLiteral("http://127.0.0.1:%1").arg(port).toUtf8());

  const QFileInfo serverBinary(args[1]);
  QFile configFile(serverBinary.dir().filePath("config.json"));
  require(configFile.open(QIODevice::ReadOnly), "read server config");
  auto config = QJsonDocument::fromJson(configFile.readAll()).object();
  config.insert("listeners", QJsonArray{QJsonObject{{"address", "127.0.0.1"}, {"port", port}, {"https", false}}});
  QFile configCopy(sandbox.filePath("config.json"));
  require(configCopy.open(QIODevice::WriteOnly), "write test config");
  configCopy.write(QJsonDocument(config).toJson());
  configCopy.close();
  require(QFile::copy(serverBinary.dir().filePath("schema.sql"), sandbox.filePath("schema.sql")), "copy schema");

  QProcess server;
  server.setProcessChannelMode(QProcess::ForwardedChannels);
  const auto start = [&] {
    server.start(serverBinary.absoluteFilePath(), {configCopy.fileName()});
    require(server.waitForStarted(), "launch Drogon");
    waitFor([] { return call("/api/v1/time").ok(); }, "server readiness");
  };
  const auto stop = [&] {
    server.terminate();
    require(server.waitForFinished(5000), "stop Drogon");
  };

  start();
  auto& api = ApiClient::instance();
  guest(api, 0);
  const auto book = call(exchange + "/create", {{"operationId", "11111111111111111111111111111111"}});
  require(book.ok(), "create book");
  const auto id = book.data.value("id").toString();
  const auto room = exchange + "/" + id;
  guest(api, 1);
  require(call(exchange + "/join", {{"code", book.data.value("invite")}}).ok(), "join book");
  api.selectProfile(0);
  QSettings().sync();

  const auto runChild = [&](const QString& stage) {
    QProcess child;
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    child.start(app.applicationFilePath(), {stage, id, sandbox.path()});
    waitFor([&] { return child.state() == QProcess::NotRunning; }, "child exit", 24000);
    require(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "child passed");
  };

  stop();
  runChild("--queue");
  openDatabase();
  const auto items = [&] {
    SyncWorker reader(api);
    return reader.items(id);
  }();
  require(items.size() == 2, "SQLite preserved queued content after child exit");

  // Reproduce a committed message whose HTTP acknowledgement never reached the sender.
  start();
  const auto committed = call(room + "/entries", items.first().data);
  require(committed.status == 201, "server committed the unacknowledged operation");
  api.selectProfile(1);
  ExchangeSocket listener(api);
  bool notePushed = false;
  QObject::connect(&listener, &ExchangeSocket::eventReceived, &app, [&](const QJsonObject& event) {
    if (event.value("bookId").toString() == id && event.value("kind").toString() == "note")
      notePushed = true;
  });
  waitFor([&] { return listener.connected(); }, "recipient websocket connected");

  // Child uses the original saved A identity while the parent listens as B.
  auto settings = QSettings();
  settings.setValue(QStringLiteral("exchange/profile"), 0);
  settings.sync();
  runChild("--flush");
  waitFor([&] { return notePushed; }, "recipient gets note notification");
  const auto feed = call(room + "/messages");
  const auto messages = feed.data.value("messages").toArray();
  require(feed.ok() && messages.size() == 2, "server contains exactly one diary and one sticky note");
  require(messages[0].toObject().value("id") == committed.data.value("id") &&
          feed.data.value("book").toObject().value("myTurn").toBool(), "retry retains ID and advances the turn once");
  stop();
  waitFor([&] { return !listener.connected(); }, "websocket detects server shutdown");
  start();
  waitFor([&] { return listener.connected(); }, "websocket reconnects without opening another client");
  require(call(room + "/archive", {{"archive", true}}).ok(), "archive book before pending note is replayed");
  SyncWorker rejected(api);
  require(rejected.enqueue(id, true, {{"bookId", id}, {"body", "retain this note"}, {"color", "sage"}}),
          "enqueue note from stale client state");
  waitFor([&] {
    const auto rows = rejected.items(id);
    return rows.size() == 1 && rows[0].state == "rejected" && rows[0].error == "archived" &&
      rows[0].data.value("body").toString() == "retain this note";
  }, "permanent rejection preserves text without retrying");
  require(rejected.discardRejected(rejected.items(id)[0].id) && rejected.items(id).isEmpty(),
          "user can explicitly discard a rejected delivery");
  stop();
  qInfo("PASS: offline queue, restart, lost acknowledgement, idempotency, reconnect, preserved rejected text");
}
