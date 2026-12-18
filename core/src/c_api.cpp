#include "tutorlume/tutorial/tutorlume_tutorial.h"
#include "tutorlume/tutorial/runtime.hpp"
#include "tutorlume/tutorial/localization.hpp"

#include <memory>

using namespace tutorlume::tutorial;

namespace {

// Adapter that forwards every query to the host callback as JSON.
class HostAdapter : public EditorAdapter {
public:
    explicit HostAdapter(const rte_host& host) : host_(host) {}

    std::string name() const override { return host_.name ? host_.name : "host"; }

    std::map<std::string, Support> capabilities() const override {
        std::map<std::string, Support> caps;
        json::Value req = json::Value::object();
        req.set("op", "capabilities");
        const json::Value answer = ask(req); // keep the temporary alive for the loop
        for (const auto& m : answer.members()) {
            if (auto s = parseSupport(m.second.asString())) caps[m.first] = *s;
        }
        return caps;
    }

    Resolution resolveObject(const ObjectRef& ref) override {
        json::Value req = json::Value::object();
        req.set("op", "resolve");
        json::Value obj = json::Value::object();
        obj.set("name", ref.name);
        obj.set("objectType", ref.objectType);
        req.set("object", obj);
        const json::Value a = ask(req);
        Resolution r;
        const std::string status = a.getString("status");
        r.status = status == "found" ? ResolutionStatus::Found
                 : status == "ambiguous" ? ResolutionStatus::Ambiguous
                 : status == "unavailable" ? ResolutionStatus::Unavailable
                 : status == "unsupported" ? ResolutionStatus::Unsupported
                 : ResolutionStatus::NotFound;
        r.handle = a.getString("handle");
        if (const json::Value* c = a.find("confidence")) r.confidence = static_cast<float>(c->asNumber());
        r.diagnostic = a.getString("diagnostic");
        return r;
    }

    std::string selection() override {
        json::Value req = json::Value::object();
        req.set("op", "selection");
        return ask(req).getString("handle");
    }

    bool hasComponent(const std::string& handle, const std::string& component) override {
        json::Value req = json::Value::object();
        req.set("op", "has_component");
        req.set("handle", handle);
        req.set("component", component);
        const json::Value answer = ask(req); // find() points into it
        const json::Value* r = answer.find("result");
        return r && r->asBool();
    }

    std::optional<json::Value> getProperty(const std::string& handle, const std::string& component, const std::string& property) override {
        json::Value req = json::Value::object();
        req.set("op", "get_property");
        req.set("handle", handle);
        req.set("component", component);
        req.set("property", property);
        const json::Value a = ask(req);
        const json::Value* found = a.find("found");
        if (!found || !found->asBool()) return std::nullopt;
        const json::Value* value = a.find("value");
        return value ? *value : json::Value();
    }

    bool hostCheck(const std::string& name) override {
        json::Value req = json::Value::object();
        req.set("op", "check");
        req.set("name", name);
        const json::Value answer = ask(req); // find() points into it
        const json::Value* r = answer.find("result");
        return r && r->asBool();
    }

    ActionResult execute(const ActionSpec& action) override {
        json::Value req = json::Value::object();
        req.set("op", "execute");
        req.set("action", action.id);
        req.set("args", action.args);
        const json::Value a = ask(req);
        const json::Value* ok = a.find("ok");
        return {ok && ok->asBool(), a.getString("error")};
    }

private:
    json::Value ask(const json::Value& request) const {
        if (!host_.request) return json::Value::object();
        const char* answer = host_.request(host_.user, json::stringify(request).c_str());
        if (!answer) return json::Value::object();
        json::ParseError error;
        auto parsed = json::parse(answer, error);
        return parsed ? *parsed : json::Value::object();
    }

    rte_host host_;
};

std::string g_lastError; // creation failures have no handle to hang the message on

json::Value diagnosticsJson(const Diagnostics& d) {
    json::Value list = json::Value::array();
    for (const auto& item : d.items()) {
        json::Value v = json::Value::object();
        v.set("code", item.code);
        v.set("severity", item.severity == Severity::Error ? "error" : item.severity == Severity::Warning ? "warning" : "info");
        v.set("path", item.path);
        v.set("message", item.message);
        list.push(std::move(v));
    }
    return list;
}

} // namespace

struct rte_runtime {
    HostAdapter adapter;
    std::unique_ptr<Runtime> runtime;
    std::string out;
    explicit rte_runtime(const rte_host& host) : adapter(host) {}
};

extern "C" {

const char* rte_version(void) { return kCoreVersion; }

rte_runtime* rte_create(const char* tutorial_json, const rte_host* host) {
    g_lastError.clear();
    if (!tutorial_json || !host) { g_lastError = "[{\"code\":\"api.null_argument\",\"severity\":\"error\",\"path\":\"\",\"message\":\"tutorial_json and host are required\"}]"; return nullptr; }
    Diagnostics diagnostics;
    auto tutorial = loadTutorial(tutorial_json, diagnostics);
    if (!tutorial) { g_lastError = json::stringify(diagnosticsJson(diagnostics)); return nullptr; }
    auto handle = std::make_unique<rte_runtime>(*host);
    handle->runtime = std::make_unique<Runtime>(std::move(*tutorial), handle->adapter);
    return handle.release();
}

void rte_destroy(rte_runtime* r) { delete r; }

const char* rte_last_error(rte_runtime* r) {
    if (!r) return g_lastError.c_str();
    r->out = json::stringify(diagnosticsJson(r->runtime->diagnostics()));
    return r->out.c_str();
}

int rte_start(rte_runtime* r) { return r && r->runtime->start() ? 1 : 0; }
void rte_restart(rte_runtime* r) { if (r) r->runtime->restart(); }

int rte_post_event(rte_runtime* r, const char* event_json) {
    if (!r || !event_json) return 0;
    json::ParseError error;
    auto doc = json::parse(event_json, error);
    if (!doc || doc->getString("type").empty()) return 0;
    Event e;
    e.type = doc->getString("type");
    if (const json::Value* p = doc->find("payload")) e.payload = *p;
    r->runtime->post(std::move(e));
    return 1;
}

const char* rte_tick(rte_runtime* r) {
    if (!r) return "[]";
    json::Value list = json::Value::array();
    for (const UiCommand& c : r->runtime->tick()) {
        json::Value v = json::Value::object();
        v.set("kind", toString(c.kind));
        v.set("step", c.stepId);
        v.set("text", c.text);
        v.set("element", c.element);
        v.set("index", c.index);
        v.set("total", c.total);
        list.push(std::move(v));
    }
    r->out = json::stringify(list);
    return r->out.c_str();
}

int rte_show_me(rte_runtime* r) { return r ? static_cast<int>(r->runtime->showMe()) : RTE_DENIED; }
int rte_do_it(rte_runtime* r) { return r ? static_cast<int>(r->runtime->doItForMe()) : RTE_DENIED; }
int rte_confirm_action(rte_runtime* r, int accept) { return r ? static_cast<int>(r->runtime->confirmAction(accept != 0)) : RTE_DENIED; }
void rte_skip(rte_runtime* r) { if (r) r->runtime->skip(); }

const char* rte_save(rte_runtime* r) {
    if (!r) return "{}";
    r->out = json::stringify(r->runtime->save());
    return r->out.c_str();
}

int rte_restore(rte_runtime* r, const char* state_json) {
    if (!r || !state_json) return 0;
    json::ParseError error;
    auto doc = json::parse(state_json, error);
    return doc && r->runtime->restore(*doc) ? 1 : 0;
}

const char* rte_snapshot(rte_runtime* r) {
    if (!r) return "{}";
    r->out = json::stringify(r->runtime->snapshot());
    return r->out.c_str();
}

const char* rte_diagnostics(rte_runtime* r) { return rte_last_error(r); }

int rte_localize(rte_runtime* r, const char* strings_json) {
    if (!r || !strings_json) return 0;
    json::ParseError error;
    auto doc = json::parse(strings_json, error);
    if (!doc) {
        r->runtime->diagnostics().error("l10n.parse", "", "JSON error at line " + std::to_string(error.line) + ": " + error.message);
        return 0;
    }
    return r->runtime->localize(*doc) ? 1 : 0;
}

int rte_set_profile(rte_runtime* r, const char* profile_json) {
    if (!r || !profile_json) return 0;
    json::ParseError error;
    auto doc = json::parse(profile_json, error);
    if (!doc || !doc->isObject()) return 0;
    LearnerProfile profile = r->runtime->profile();
    if (doc->find("level")) {
        auto level = parseLevel(doc->getString("level"));
        if (!level) return 0;
        profile.level = *level;
    }
    if (const json::Value* h = doc->find("showHints")) {
        if (!h->isBool()) return 0;
        profile.showHints = h->asBool();
    }
    r->runtime->setProfile(profile);
    return 1;
}

const char* rte_choose_locale(rte_runtime* r, const char* requested, const char* available_json, const char* fallback) {
    static std::string none;
    std::string& out = r ? r->out : none;
    out = fallback ? fallback : "";
    if (!requested || !available_json) return out.c_str();
    json::ParseError error;
    auto doc = json::parse(available_json, error);
    if (!doc || !doc->isArray()) return out.c_str();
    std::vector<std::string> available;
    for (const auto& item : doc->items()) if (item.isString()) available.push_back(item.asString());
    out = chooseLocale(requested, available, out);
    return out.c_str();
}

} // extern "C"
