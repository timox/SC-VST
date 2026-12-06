// The relay's API client against a small fake engine that mirrors the TimoxVasio rules it relies
// on: subprotocol check, 409 on a taken instance slot, revision-checked configuration.apply,
// per-connection client.routing.publish with increasing revisions, names dropped on disconnect.
#include "../relay/api.h"
#include <cstdio>
#include <set>

using namespace timox::relay;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

struct FakeEngine {
    httplib::Server server;
    std::mutex lock;
    json state = {{"configurationRevision", 1}, {"engine", {{"sampleRate", 48000}}}};
    std::map<std::string, std::pair<int, json>> published;   // clientId -> (connection, payload)
    std::set<std::string> protocols;
    std::atomic<int> nextConnection{1}, kick{0};
    std::atomic<bool> strictLegacy{false};   // behave like an engine without the attachment fields
    std::thread thread;
    int port = 0;

    FakeEngine() {
        server.Get("/api/v1/state", [this](const httplib::Request&, httplib::Response& res) {
            std::lock_guard<std::mutex> g(lock);
            res.set_content(state.dump(), "application/json");
        });
        server.Put("/api/v1/application-instances", [this](const httplib::Request& req, httplib::Response& res) {
            const auto body = json::parse(req.body);
            if (body["index"] == 1) { res.status = 409; res.set_content("taken", "text/plain"); return; }
            std::lock_guard<std::mutex> g(lock);
            state["claimed"] = body;
        });
        server.set_pre_request_handler([this](const httplib::Request& req, httplib::Response& res) {
            if (req.matched_route == "/api/v1/ws") {
                std::lock_guard<std::mutex> g(lock);
                protocols.insert(req.get_header_value("Sec-WebSocket-Protocol"));
                if (req.get_header_value("Sec-WebSocket-Protocol") != "vasio.api.v1") { res.status = 400; return httplib::Server::HandlerResponse::Handled; }
            }
            return httplib::Server::HandlerResponse::Unhandled;
        });
        server.WebSocket("/api/v1/ws", [this](const httplib::Request&, httplib::ws::WebSocket& ws) {
            const int connection = nextConnection++;
            const int kicked = kick.load();
            // Sub-second server read timeouts fail at once with this cpp-httplib build on Linux; 1 s still
            // lets the loop interleave event noise with replies.
            ws.set_read_timeout(1, 0);
            ws.send(json{{"event", "status"}, {"payload", {{"hello", true}}}}.dump());
            while (ws.is_open() && kick.load() == kicked) {
                ws.send(json{{"event", "audio.meter"}, {"payload", {{"level", 0.5}}}}.dump());   // event noise
                std::string message;
                const auto r = ws.read(message);
                if (r == httplib::ws::Fail) break;
                if (r != httplib::ws::Text) continue;
                const auto request = json::parse(message);
                const auto id = request["id"];
                json reply{{"id", id}, {"success", true}, {"result", {{"accepted", true}}}};
                std::lock_guard<std::mutex> g(lock);
                if (request["command"] == "configuration.apply") {
                    if (request["payload"]["expectedConfigurationRevision"] != state["configurationRevision"])
                        reply = {{"id", id}, {"success", false}, {"error", {{"code", "CONFIGURATION_CONFLICT"}, {"message", "stale"}}}};
                    else { state["configurationRevision"] = state["configurationRevision"].get<int>() + 1; state["configuredRoutes"] = request["payload"]["routes"]; }
                } else if (request["command"] == "client.routing.publish") {
                    const auto& p = request["payload"];
                    if (strictLegacy && (p.contains("attachment") || p.contains("displayName"))) {
                        reply = {{"id", id}, {"success", false}, {"error", {{"code", "INVALID_CLIENT_ROUTING"}, {"message", "Invalid client routing envelope"}}}};
                        ws.send(reply.dump());
                        continue;
                    }
                    const auto clientId = p["clientId"].get<std::string>();
                    auto found = published.find(clientId);
                    if (found != published.end() && found->second.first == connection && found->second.second["revision"] >= p["revision"])
                        reply = {{"id", id}, {"success", false}, {"error", {{"code", "STALE_CLIENT_ROUTING"}, {"message", "Routing revision must increase"}}}};
                    else published[clientId] = {connection, p};
                } else {
                    reply = {{"id", id}, {"success", false}, {"error", {{"code", "UNKNOWN"}, {"message", "?"}}}};
                }
                ws.send(json{{"event", "status"}}.dump());   // an event before the reply
                ws.send(reply.dump());
            }
            std::lock_guard<std::mutex> g(lock);
            for (auto it = published.begin(); it != published.end();)
                it = it->second.first == connection ? published.erase(it) : std::next(it);
        });
        port = server.bind_to_any_port("127.0.0.1");
        thread = std::thread([this] { server.listen_after_bind(); });
        server.wait_until_ready();
    }
    ~FakeEngine() { server.stop(); thread.join(); }
    json names(const std::string& clientId) {
        std::lock_guard<std::mutex> g(lock);
        auto it = published.find(clientId);
        return it == published.end() ? json() : it->second.second;
    }
    template <class F> bool eventually(F f) {
        for (int i = 0; i < 200; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
        return false;
    }
};

static json report(const std::string& name) {
    return {{"processId", 4242}, {"processName", "scfx-relay.exe"},
            {"sources", json::array({{{"id", "in"}, {"name", name}, {"inputChannels", {1, 2}}, {"gain", 1}, {"mute", false}}})},
            {"outputs", json::array({{{"id", "out"}, {"name", name}, {"outputChannels", {1, 2}}, {"gain", 1}}})},
            {"routes", json::array()}};
}

int main() {
    FakeEngine engine;
    Api api(engine.port);

    CHECK(api.state()["configurationRevision"] == 1);
    int status = 0;
    try { api.putInstance({{"pid", 1}, {"processStart", "9"}, {"index", 1}}); } catch (const HttpStatus& e) { status = e.status; }
    CHECK(status == 409);
    api.putInstance({{"pid", 1}, {"processStart", "9"}, {"index", 2}});
    CHECK(api.state()["claimed"]["index"] == 2);

    api.apply({{"routes", json::array({route("a", "x", "y")})}, {"expectedConfigurationRevision", 1}});
    CHECK(api.state()["configurationRevision"] == 2);
    std::string error;
    try { api.apply({{"routes", json::array()}, {"expectedConfigurationRevision", 1}}); } catch (const std::runtime_error& e) { error = e.what(); }
    CHECK(error == "CONFIGURATION_CONFLICT: stale");
    CHECK(engine.protocols.count("vasio.api.v1") == 1 && engine.protocols.size() == 1);

    {
        Publisher publisher(api);
        publisher.set("scfx.a", report("Renoise · Basse"));
        CHECK(publisher.waitPublished(std::chrono::seconds(5)));
        auto names = engine.names("scfx.a");
        CHECK(names["sources"][0]["name"] == "Renoise · Basse" && names["clientId"] == "scfx.a" && names["revision"] == 1);

        // Unchanged report: nothing resent. Changed report: higher revision on the same connection.
        const auto before = publisher.accepted();
        publisher.set("scfx.a", report("Renoise · Basse"));
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK(publisher.accepted() == before);
        publisher.set("scfx.a", report("Renoise · Lead"));
        CHECK(engine.eventually([&] { return engine.names("scfx.a")["sources"][0]["name"] == "Renoise · Lead"; }));
        CHECK(engine.names("scfx.a")["revision"] == 2 && publisher.error().empty());

        // A second client on the same connection (scsynth annotated by the relay).
        auto sc = report("Renoise · Lead · SC"); sc["processName"] = "scsynth.exe";
        publisher.set("scfx.a.sc", sc);
        CHECK(engine.eventually([&] { return !engine.names("scfx.a.sc").is_null(); }));

        // The engine drops names with the connection: the publisher reconnects and republishes both.
        engine.kick++;
        CHECK(engine.eventually([&] { return engine.names("scfx.a").is_null() || engine.names("scfx.a")["revision"] > 3; }));
        CHECK(engine.eventually([&] {
            return engine.names("scfx.a")["sources"][0]["name"] == "Renoise · Lead" && !engine.names("scfx.a.sc").is_null(); }));
        CHECK(engine.names("scfx.a")["revision"] > 3);

        // Removing a client reconnects, so the engine forgets it while the other stays published.
        publisher.remove("scfx.a.sc");
        CHECK(engine.eventually([&] { return engine.names("scfx.a.sc").is_null() && !engine.names("scfx.a").is_null(); }));
    }
    // Relay exit closes the connection: every name disappears.
    CHECK(engine.eventually([&] { return engine.names("scfx.a").is_null(); }));

    // Host attachment: published as is by a current engine; an older engine rejects it once and
    // the publisher falls back to names only, without retrying forever.
    {
        auto attached = report("AudioPluginServer64 · Track 1");
        attached["displayName"] = "AudioPluginServer64 · Track 1";
        attached["attachment"] = {{"kind", "pluginInsert"}, {"hostProcessId", 20812}, {"hostProcessName", "AudioPluginServer64.exe"},
            {"label", "Track 1"}, {"transport", "sharedMemory"}};
        attached["sources"][0]["active"] = true; attached["sources"][0]["hostSide"] = "replacesTrackInput";
        CHECK(legacyReport(attached) == report("AudioPluginServer64 · Track 1"));
        {
            Publisher publisher(api);
            publisher.set("scfx.b", attached);
            CHECK(engine.eventually([&] { return engine.names("scfx.b").contains("attachment"); }));
            CHECK(engine.names("scfx.b")["attachment"]["label"] == "Track 1" && engine.names("scfx.b")["sources"][0]["active"] == true);
        }
        engine.strictLegacy = true;
        {
            Publisher publisher(api);
            publisher.set("scfx.c", attached);
            CHECK(publisher.waitPublished(std::chrono::seconds(5)));
            CHECK(!engine.names("scfx.c").is_null() && !engine.names("scfx.c").contains("attachment"));
            CHECK(!engine.names("scfx.c")["sources"][0].contains("active") && publisher.error().empty());
        }
        engine.strictLegacy = false;
    }

    if (!failures) std::puts("relay api: all checks passed");
    return failures ? 1 : 0;
}
