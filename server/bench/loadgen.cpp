#include <drogon/HttpAppFramework.h>
#include <drogon/HttpClient.h>
#include <drogon/utils/coroutine.h>
#include <trantor/net/EventLoop.h>
#include <trantor/utils/Logger.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
using namespace drogon;

struct Run {
    std::vector<double> latencyMs;
    Clock::time_point start;
    double elapsed = 0.0;
    std::size_t remaining;
    unsigned errors = 0;
    std::string firstError;

    void fail(std::string message) {
        if (errors++ == 0) firstError = std::move(message);
    }
};

Task<> driveLane(const HttpClientPtr &client, const Json::Value &lane, Run &run, trantor::EventLoop &loop) {
    for (const auto &job : lane) {
        const auto request = HttpRequest::newHttpJsonRequest(job["body"]);
        request->setMethod(Post);
        request->setPath(job["path"].asString());
        request->addHeader("Authorization", "Bearer " + job["token"].asString());
        const auto start = Clock::now();
        try {
            const auto response = co_await client->sendRequestCoro(request, 10.0);
            const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            const int status = response->getStatusCode();
            const auto json = response->getJsonObject();
            const bool valid = json && (status == 201
                ? (*json)["id"].isInt64()
                : ((*json)["state"] == "queued" || (*json)["state"] == "matched"));
            if (status == job["status"].asInt() && valid) {
                run.latencyMs.push_back(elapsed);
            } else {
                run.fail("Unexpected HTTP " + std::to_string(status) + " from " + request->path());
            }
        } catch (const std::exception &error) {
            run.fail(error.what());
        }
    }
    if (--run.remaining == 0) {
        run.elapsed = std::chrono::duration<double>(Clock::now() - run.start).count();
        loop.quit();
    }
}

void requireLocalOrigin(std::string_view origin) {
    constexpr std::string_view prefix = "http://127.0.0.1:";
    if (!origin.starts_with(prefix)) throw std::runtime_error("Expected a local HTTP origin on 127.0.0.1");
    origin.remove_prefix(prefix.size());
    unsigned port = 0;
    const auto [end, error] = std::from_chars(origin.data(), origin.data() + origin.size(), port);
    if (error != std::errc{} || end != origin.data() + origin.size() || port == 0 || port > 65535)
        throw std::runtime_error("Invalid port");
}

double percentile(const std::vector<double> &values, double fraction) {
    if (values.empty()) return 0.0;
    return values[static_cast<std::size_t>(std::ceil(fraction * values.size())) - 1];
}
} // namespace

int main(int argc, char **argv) {
    try {
        trantor::Logger::setLogLevel(trantor::Logger::kWarn);
        trantor::Logger::setOutputFunction(
            [](const char *text, std::uint64_t length) { std::cerr.write(text, length); },
            [] { std::cerr.flush(); });
        if (argc != 3) throw std::runtime_error("Usage: soulharbor-loadgen http://127.0.0.1:PORT jobs.json");
        const std::string origin = argv[1];
        requireLocalOrigin(origin);
        std::ifstream file(argv[2]);
        if (!file) throw std::runtime_error("Cannot open fixture");
        Json::Value jobs;
        file >> jobs;
        if (!jobs.isArray() || jobs.empty() || jobs.size() > 128)
            throw std::runtime_error("Expected 1 to 128 request lanes");

        auto &loop = *app().getLoop();
        std::vector<HttpClientPtr> clients;
        Run run{.remaining = jobs.size()};
        std::size_t warming = jobs.size();
        std::size_t expected = 0;
        for (const auto &lane : jobs) {
            if (!lane.isArray() || lane.empty()) throw std::runtime_error("Unexpected empty lane");
            expected += lane.size();
            clients.push_back(HttpClient::newHttpClient(origin, &loop));
        }
        run.latencyMs.reserve(expected);
        loop.queueInLoop([&] {
            for (const auto &client : clients) {
                const auto warmup = HttpRequest::newHttpRequest();
                warmup->setPath("/api/v1/time");
                client->sendRequest(warmup, [&](ReqResult result, const HttpResponsePtr &response) {
                    if (result != ReqResult::Ok || !response || response->getStatusCode() != k200OK)
                        run.fail("HTTP warm-up failed");
                    if (--warming != 0) return;
                    if (run.errors) {
                        loop.quit();
                        return;
                    }
                    run.start = Clock::now();
                    for (Json::ArrayIndex index = 0; index < jobs.size(); ++index) {
                        async_run([&, index] { return driveLane(clients[index], jobs[index], run, loop); });
                    }
                }, 10.0);
            }
        });
        loop.loop();

        std::ranges::sort(run.latencyMs);
        Json::Value report;
        report["requested"] = Json::UInt64(expected);
        report["ok"] = Json::UInt64(run.latencyMs.size());
        report["errors"] = run.errors;
        report["first_error"] = run.firstError;
        report["seconds"] = run.elapsed;
        report["qps"] = run.elapsed > 0 ? run.latencyMs.size() / run.elapsed : 0.0;
        report["p50_ms"] = percentile(run.latencyMs, 0.50);
        report["p99_ms"] = percentile(run.latencyMs, 0.99);
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        std::cout << Json::writeString(writer, report) << '\n';
        return run.errors ? 1 : 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
