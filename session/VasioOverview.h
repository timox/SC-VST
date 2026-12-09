#pragma once
// TimoxVasio tab of TimoxVasio SC FX: what GET /api/v1/state says, as text for the editor. Portable so
// it is unit-tested. Only the API is read: availability, engine format and the routes it carries.
#include "EngineCheck.h"
#include <sstream>
#include <string>
#include <vector>

namespace timox::scfx {
struct VasioOverview {
    bool reachable = false;
    std::string engine;                 // version, format, driver: one line per item
    std::vector<std::string> routes;    // "source -> destination", one per route
    unsigned instanceRoutes = 0;        // routes requested by TimoxVasio SC FX instances
};

// "virtual:TimoxVasio:app:renoise.exe:slot2:output:1" -> "renoise.exe slot2 output 1".
inline std::string endpointLabel(std::string id) {
    for (const std::string prefix : {"virtual:TimoxVasio:", "app:"})
        if (id.compare(0, prefix.size(), prefix) == 0) id.erase(0, prefix.size());
    for (auto& c : id) if (c == ':') c = ' ';
    return id;
}

inline VasioOverview vasioOverview(bool reachable, const std::string& body,bool french=true) {
    auto tr=[&](std::string_view value){return uiText(value,french);};
    using nlohmann::json;
    VasioOverview view;
    const auto check = checkEngine(reachable, body);
    view.reachable = check.result != EngineCheck::Result::Unreachable;
    std::ostringstream engine;
    engine << describe(check,french);
    if (!view.reachable) { view.engine = engine.str(); return view; }
    const auto state = json::parse(body, nullptr, false);
    const auto& e = state["engine"];
    auto text = [](const json& o, const char* key) -> std::string {
        if (!o.is_object() || !o.contains(key) || o[key].is_null()) return {};
        return o[key].is_string() ? o[key].get<std::string>() : o[key].dump();
    };
    if (!text(state, "apiVersion").empty()) engine << "\r\nAPI " << text(state, "apiVersion");
    if (!text(e, "sampleRate").empty())
        engine << "\r\nFormat : " << text(e, "sampleRate") << " Hz, " << (text(e, "bufferFrames").empty() ? "?" : text(e, "bufferFrames")) << tr(" échantillons");
    if (!text(e, "physicalDriverId").empty()) engine << tr("\r\nPilote physique : ") << text(e, "physicalDriverId");
    view.engine = engine.str();
    if (state.contains("routes") && state["routes"].is_array())
        for (const auto& r : state["routes"]) {
            const auto id = text(r, "id");
            const bool ours = id.compare(0, 24, "com.timoxvasio.scfx.vst.") == 0;
            view.instanceRoutes += ours;
            std::string line = endpointLabel(text(r, "sourceEndpointId")) + "  ->  " + endpointLabel(text(r, "destinationEndpointId"));
            if (r.is_object() && r.value("mute", false)) line += tr("  (muette)");
            if (ours) line += "  [SC FX]";
            view.routes.push_back(line);
        }
    return view;
}
}
