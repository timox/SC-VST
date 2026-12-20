#pragma once
// TimoxVasio control API client used by the relay: REST state and instance claims, WebSocket
// configuration transactions, and the persistent connection that keeps this client's port names
// published (client.routing.publish). Portable: also built by the Linux tests against a fake engine.
#include "../third_party/httplib/httplib.h"
#include "routing.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace timox::relay {

struct HttpStatus : std::runtime_error {
    int status;
    HttpStatus(int code, const std::string& what) : std::runtime_error(what), status(code) {}
};

inline std::string requestId() {
    static std::mutex lock;
    static std::mt19937_64 random{std::random_device{}()};
    std::lock_guard<std::mutex> guard(lock);
    char text[40];
    std::snprintf(text, sizeof text, "%016llx%016llx",
        static_cast<unsigned long long>(random()), static_cast<unsigned long long>(random()));
    return text;
}

class Api {
public:
    explicit Api(int port = 52525, std::string host = "127.0.0.1") : port_(port), host_(std::move(host)) {}
    int port() const { return port_; }
    const std::string& host() const { return host_; }
    std::string websocketUrl() const { return "ws://" + host_ + ":" + std::to_string(port_) + "/api/v1/ws"; }

    json state() const {
        httplib::Client client(host_, port_);
        timeouts(client);
        auto res = client.Get("/api/v1/state");
        if (!res) throw std::runtime_error("TimoxVasio API unavailable: " + httplib::to_string(res.error()));
        if (res->status != 200) throw HttpStatus(res->status, "TimoxVasio state: HTTP " + std::to_string(res->status));
        return json::parse(res->body);
    }
    // One command on a short-lived connection subscribed to no event: the engine sends only the reply.
    // The read timeout is the call's own limit.
    void apply(const json& payload) const { command("configuration.apply", payload); }
    json command(const std::string& name, const json& payload) const {
        httplib::ws::WebSocketClient ws(websocketUrl() + "?events=", {{"Sec-WebSocket-Protocol", "vasio.api.v1"}});
        ws.set_connection_timeout(8);
        ws.set_read_timeout(8, 0);
        ws.set_write_timeout(8);
        if (!ws.connect()) throw std::runtime_error("TimoxVasio WebSocket unavailable.");
        const auto id = requestId();
        if (!ws.send(json{{"id", id}, {"command", name}, {"payload", payload}}.dump()))
            throw std::runtime_error("TimoxVasio WebSocket send failed.");
        const auto reply = awaitReply(ws, id, std::chrono::steady_clock::now() + std::chrono::seconds(8));
        ws.close();
        return reply;
    }
    // Reads until the reply carrying `id`; throws "<code>: <message>" when the engine refuses.
    static json awaitReply(httplib::ws::WebSocketClient& ws, const std::string& id,
                           std::chrono::steady_clock::time_point deadline) {
        for (;;) {
            std::string message;
            const auto r = ws.read(message);
            if (r == httplib::ws::Timeout) {
                if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("TimoxVasio command timed out.");
                continue;
            }
            if (r != httplib::ws::Text || message.size() > 4194304)
                throw std::runtime_error("TimoxVasio connection closed or response too large.");
            const auto reply = json::parse(message, nullptr, false);
            if (reply.is_discarded() || field(reply, "id") != id) continue;
            if (!reply.value("success", false)) {
                const auto& error = reply.contains("error") ? reply["error"] : json::object();
                throw std::runtime_error(field(error, "code") + ": " + field(error, "message"));
            }
            return reply;
        }
    }

private:
    int port_;
    std::string host_;
    static void timeouts(httplib::Client& client) {
        client.set_connection_timeout(3);
        client.set_read_timeout(3);
        client.set_write_timeout(3);
    }
};

// Publication of a client's ports, keyed by clientId. A report is sent when it changes, without
// waiting for an acknowledgement: whoever wants to know what the engine holds reads its state. The
// engine drops a client's names when the connection that published them closes, so the connection
// stays open while there is something published. It subscribes to no event (?events=): the engine
// sends only command replies, read by a thread that blocks until a message or the end of the link.
// The publishing thread wakes only on a change, a stop or that end. If the connection drops,
// nothing is retried on a timer: the next change reconnects and republishes everything.
class Publisher {
public:
    explicit Publisher(const Api& api) : api_(api), worker_([this] { run(); }) {}
    ~Publisher() {
        { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
        changed_.notify_all();
        worker_.join();
    }
    Publisher(const Publisher&) = delete;
    Publisher& operator=(const Publisher&) = delete;

    // Report without revision; the publisher numbers it. An identical report is not resent.
    void set(const std::string& clientId, json report) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& slot = desired_[clientId];
        if (slot == report) return;
        slot = std::move(report);
        dirty_ = true; synced_ = false;
        changed_.notify_all();
    }
    void remove(const std::string& clientId) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (desired_.erase(clientId)) { dirty_ = true; synced_ = false; reconnect_ = true; changed_.notify_all(); }
    }
    std::string error() const { std::lock_guard<std::mutex> lock(mutex_); return error_; }
    // Count of accepted publications, for tests and diagnostics.
    unsigned long long accepted() const { return accepted_.load(); }
    // Wait until every desired report has been accepted on the current connection.
    bool waitPublished(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        return published_.wait_for(lock, timeout, [this] { return synced_ && connected_; });
    }

private:
    const Api& api_;
    mutable std::mutex mutex_;
    std::condition_variable changed_, published_;
    std::map<std::string, json> desired_;
    bool dirty_ = false, synced_ = false, reconnect_ = false, stopping_ = false, connected_ = false, linkEnded_ = false;
    std::string error_;
    std::uint64_t revision_ = 0;
    std::atomic<unsigned long long> accepted_{0};
    std::thread worker_;

    void run() {
        while (true) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                changed_.wait(lock, [this] { return stopping_ || !desired_.empty(); });
                if (stopping_) return;
                reconnect_ = false; linkEnded_ = false;
                dirty_ = true; synced_ = false;     // a new connection starts with nothing published
            }
            try {
                httplib::ws::WebSocketClient ws(api_.websocketUrl() + "?events=", {{"Sec-WebSocket-Protocol", "vasio.api.v1"}});
                ws.set_connection_timeout(3);
                ws.set_write_timeout(3);            // no read timeout: the reader waits
                if (!ws.connect()) throw std::runtime_error("TimoxVasio WebSocket unavailable.");
                { std::lock_guard<std::mutex> lock(mutex_); connected_ = true; }
                std::thread reader([this, &ws] { drain(ws); });
                // Closing sends the close frame; the reader sees the engine's reply and returns.
                try { serve(ws); } catch (...) { ws.close(); reader.join(); throw; }
                ws.close();
                reader.join();
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mutex_);
                error_ = e.what();
            }
            std::unique_lock<std::mutex> lock(mutex_);
            connected_ = false; synced_ = false;
            if (stopping_) return;
            // Reconnect only when something new must be published (or a client was removed).
            if (!reconnect_) { dirty_ = false; changed_.wait(lock, [this] { return stopping_ || dirty_ || reconnect_; }); }
        }
    }
    // Legacy command replies: a refused publication is kept for the log and the status.
    void drain(httplib::ws::WebSocketClient& ws) {
        std::string message;
        while (ws.read(message) != httplib::ws::Fail) {
            const auto reply = json::parse(message, nullptr, false);
            if (reply.is_object() && reply.contains("success") && reply["success"] == false && reply.contains("error")) {
                std::lock_guard<std::mutex> lock(mutex_);
                error_ = field(reply["error"], "code") + ": " + field(reply["error"], "message");
            }
        }
        std::lock_guard<std::mutex> lock(mutex_);
        linkEnded_ = true;
        changed_.notify_all();
    }
    // Publish pending reports, then wait for a change, a stop or the end of the link.
    void serve(httplib::ws::WebSocketClient& ws) {
        const bool oneWay = api_.state().value("routingPublishNoReply",false);
        std::map<std::string, json> sent;
        std::map<std::string, std::string> failures;
        while (true) {
            std::map<std::string, json> pending;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                changed_.wait(lock, [this] { return stopping_ || reconnect_ || dirty_ || linkEnded_; });
                if (stopping_ || reconnect_) return;
                if (linkEnded_) throw std::runtime_error("TimoxVasio connection closed.");
                for (const auto& [id, report] : desired_) if (sent[id] != report) pending[id] = report;
                dirty_ = false;
            }
            for (const auto& [id, report] : pending) {
                json payload = report;
                payload["clientId"] = id;
                payload["revision"] = ++revision_;
                json message{{"command","client.routing.publish"},{"payload",payload}};
                if (!oneWay) message["id"] = requestId();
                if (!ws.send(message.dump())) throw std::runtime_error("TimoxVasio WebSocket send failed.");
                // The relay publishes names. It never waits for the host to start audio.
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                sent[id] = report;
                // The socket owns all names, even if the HTTP verification fails.
                try {
                    const auto snapshot = api_.state();
                    const auto matches = [&](const json& item) {
                        for (auto key : {"clientId","processId","processStart","revision"})
                            if (!item.contains(key) || item.at(key) != payload.at(key)) return false;
                        return true;
                    };
                    const auto& reports = snapshot.at("clientRoutings");
                    if (std::any_of(reports.begin(), reports.end(), matches)) {
                        failures.erase(id);
                        ++accepted_;
                    } else {
                        failures[id] = "TimoxVasio publication not confirmed: " + id;
                        if (snapshot.contains("clientRoutingErrors"))
                            for (const auto& item : snapshot.at("clientRoutingErrors"))
                                if (matches(item)) failures[id] = item.at("error").dump();
                    }
                } catch (const std::exception& e) {
                    failures[id] = id + ": " + e.what();
                }
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (!dirty_ && !reconnect_ && !linkEnded_) {
                    synced_ = failures.empty();
                    error_ = synced_ ? "" : failures.begin()->second;
                    published_.notify_all();
                }
            }
        }
    }
};
}
