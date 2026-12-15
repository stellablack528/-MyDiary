#include "Api.h"
#include "ExchangeEvents.h"
#include "CapsuleVault.h"
#include "WordFilter.h"

#include <sqlite3.h>
#include <sys/stat.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>

namespace fs = std::filesystem;
using namespace api;

int main(int argc, char **argv) {
    try {
        umask(0077);
        const auto configPath = fs::absolute(argc > 1 ? argv[1] : "config.json");
        std::ifstream configFile(configPath);
        if (!configFile) throw std::runtime_error("Cannot read config.json");
        Json::Value config;
        configFile >> config;
        auto &clientConfig = config["db_clients"][0];
        auto filename = fs::path(clientConfig["filename"].asString());
        if (filename.empty()) throw std::runtime_error("Configure the exchange SQLite filename");
        if (filename.is_relative()) filename = configPath.parent_path() / filename;
        fs::create_directories(filename.parent_path());
        // Drogon passes this value through a key-value connection string.
        std::string connectionFilename = "'";
        for (const char c : filename.string()) {
            if (c == '\\' || c == '\'') connectionFilename += '\\';
            connectionFilename += c;
        }
        clientConfig["filename"] = connectionFilename + "'";

        std::ifstream schemaFile(configPath.parent_path() / "schema.sql");
        if (!schemaFile) throw std::runtime_error("Cannot read schema.sql beside the config");
        const std::string schema{std::istreambuf_iterator<char>(schemaFile), {}};
        sqlite3 *handle = nullptr;
        const auto opened = sqlite3_open(filename.c_str(), &handle);
        std::unique_ptr<sqlite3, decltype(&sqlite3_close)> sqlite(handle, sqlite3_close);
        if (opened != SQLITE_OK) throw std::runtime_error("Cannot open exchange database");
        sqlite3_busy_timeout(handle, 5000);
        if (sqlite3_exec(handle, schema.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(handle));
        }
        bool existingCapsules = false;
        if (sqlite3_exec(handle, "SELECT 1 FROM capsule_keys LIMIT 1", [](void *found, int, char **, char **) {
            *static_cast<bool *>(found) = true;
            return 0;
        }, &existingCapsules, nullptr) != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(handle));

        auto keyFile = fs::path(config.get("capsule_master_key_file", "").asString());
        if (keyFile.empty()) keyFile = filename.string() + ".capsule-key";
        else if (keyFile.is_relative()) keyFile = configPath.parent_path() / keyFile;
        initializeCapsuleVault(keyFile, existingCapsules);
        auto wordFile = fs::path(config.get("anonymous_word_file", "").asString());
        if (wordFile.empty()) {
            wordFile = fs::read_symlink("/proc/self/exe").parent_path() / "anonymous-words.txt";
        } else if (wordFile.is_relative()) {
            wordFile = configPath.parent_path() / wordFile;
        }
        initializeWordFilter(wordFile);
        config.removeMember("capsule_master_key_file");
        config.removeMember("anonymous_word_file");
        sqlite.reset();
        // Allow Drogon to configure SQLite threading before it opens its pool.
        if (sqlite3_shutdown() != SQLITE_OK) throw std::runtime_error("Cannot reset SQLite after schema setup");

        auto &server = app();
        server.loadConfigJson(config);
        registerAuthFilter();
        registerAuth();
        registerCapsuleVault();
        registerExchange();
        registerExchangeEvents();
        server.setExceptionHandler([](const std::exception &error, const HttpRequestPtr &,
                                      std::function<void(const HttpResponsePtr &)> &&reply) {
            if (const auto *expected = dynamic_cast<const Error *>(&error)) {
                reply(problem(expected->status, expected->what()));
            } else {
                LOG_ERROR << "An exchange API request failed";
                reply(problem(k500InternalServerError, "server_error"));
            }
        });
        server.registerHandler("/api/v1/time", [](const HttpRequestPtr &,
            std::function<void(const HttpResponsePtr &)> &&reply) {
            using namespace std::chrono;
            Json::Value data;
            data["utcMs"] = Json::Int64(duration_cast<milliseconds>(
                system_clock::now().time_since_epoch()).count());
            reply(json(data));
        }, {Get});
        server.run();
    } catch (const std::exception &error) {
        std::cerr << "SoulHarbor: " << error.what() << '\n';
        return 1;
    }
}
