#include "tutorlume/tutorial/model.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace tutorlume::tutorial {

const char* toString(Support s) {
    switch (s) {
        case Support::Native: return "native";
        case Support::Partial: return "partial";
        case Support::Emulated: return "emulated";
        case Support::Unsupported: return "unsupported";
    }
    return "unsupported";
}

std::optional<Support> parseSupport(std::string_view s) {
    if (s == "native") return Support::Native;
    if (s == "partial") return Support::Partial;
    if (s == "emulated") return Support::Emulated;
    if (s == "unsupported") return Support::Unsupported;
    return std::nullopt;
}

bool isKnownCapability(std::string_view id) {
    static const char* const kKnown[] = {"selection.read", "objects.inspect", "ui.highlight", "actions.execute",
                                         "actions.undo", "events.subscribe", "ui.blocking", "timeline.inspect"};
    for (const char* k : kKnown) if (id == k) return true;
    return false;
}

const std::vector<ActionInfo>& actionCatalog() {
    static const std::vector<ActionInfo> kCatalog = {
        {"editor.open_panel", 0, "panel"},
        {"editor.focus_element", 0, "element"},
        {"editor.select_object", 1, "object"},
        {"editor.create_object", 2, "name"},
        {"editor.add_component", 2, "object,component"},
        {"editor.create_folder", 2, "path"},
        {"editor.set_property", 3, "object,property,value"},
        {"editor.import_asset", 4, "path"},
        {"host.run", 2, "name"}, // an action the host application registered; unknown names fail
    };
    return kCatalog;
}

const ActionInfo* findAction(std::string_view id) {
    for (const auto& a : actionCatalog()) if (id == a.id) return &a;
    return nullptr;
}

namespace {

using json::Value;

struct Loader {
    Diagnostics& diag;

    static bool validId(const std::string& s) {
        if (s.empty()) return false;
        const auto okFirst = [](char c) { return std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)); };
        if (!okFirst(s[0])) return false;
        return std::all_of(s.begin(), s.end(), [&](char c) { return okFirst(c) || c == '.' || c == '_' || c == '-'; });
    }

    // Reports unknown keys so typos in authored tutorials never go unnoticed.
    void checkKeys(const Value& obj, const std::string& path, std::initializer_list<const char*> allowed) {
        for (const auto& m : obj.members()) {
            const bool ok = std::any_of(allowed.begin(), allowed.end(), [&](const char* a) { return m.first == a; });
            if (!ok) diag.error("definition.unknown_key", path + "/" + m.first, "unknown property '" + m.first + "'");
        }
    }

    bool requireString(const Value& obj, const char* key, const std::string& path, std::string& out, bool required = true) {
        const Value* v = obj.find(key);
        if (!v) {
            if (required) diag.error("definition.missing_property", path + "/" + key, std::string("missing required property '") + key + "'");
            return false;
        }
        if (!v->isString() || (required && v->asString().empty())) {
            diag.error("definition.wrong_type", path + "/" + key, std::string("'") + key + "' must be a non-empty string");
            return false;
        }
        out = v->asString();
        return true;
    }

    bool objectRef(const Value* v, const std::string& path, ObjectRef& out) {
        if (!v || !v->isObject()) {
            diag.error("definition.wrong_type", path, "expected an object reference like {\"name\": \"Main Camera\"}");
            return false;
        }
        checkKeys(*v, path, {"name", "objectType"});
        const bool ok = requireString(*v, "name", path, out.name);
        requireString(*v, "objectType", path, out.objectType, false);
        return ok;
    }

    std::optional<Condition> condition(const Value& v, const std::string& path, int depth) {
        if (!v.isObject()) { diag.error("definition.wrong_type", path, "a condition must be an object"); return std::nullopt; }
        if (depth > 16) { diag.error("definition.too_deep", path, "conditions are nested too deeply"); return std::nullopt; }
        std::string type;
        if (!requireString(v, "type", path, type)) return std::nullopt;
        Condition c;
        if (type == "manual") {
            checkKeys(v, path, {"type"});
            c.kind = ConditionKind::Manual;
        } else if (type == "selection-matches" || type == "object-exists") {
            checkKeys(v, path, {"type", "object"});
            c.kind = type == "object-exists" ? ConditionKind::ObjectExists : ConditionKind::SelectionMatches;
            if (!objectRef(v.find("object"), path + "/object", c.object)) return std::nullopt;
        } else if (type == "component-exists") {
            checkKeys(v, path, {"type", "object", "component"});
            c.kind = ConditionKind::ComponentExists;
            bool ok = objectRef(v.find("object"), path + "/object", c.object);
            ok = requireString(v, "component", path, c.component) && ok;
            if (!ok) return std::nullopt;
        } else if (type == "property-equals" || type == "property-changed") {
            checkKeys(v, path, {"type", "object", "component", "property", "value"});
            c.kind = type == "property-equals" ? ConditionKind::PropertyEquals : ConditionKind::PropertyChanged;
            bool ok = objectRef(v.find("object"), path + "/object", c.object);
            ok = requireString(v, "property", path, c.property) && ok;
            requireString(v, "component", path, c.component, false);
            if (c.kind == ConditionKind::PropertyEquals) {
                if (const Value* value = v.find("value")) c.value = *value;
                else { diag.error("definition.missing_property", path + "/value", "property-equals needs a 'value'"); ok = false; }
            }
            if (!ok) return std::nullopt;
        } else if (type == "event-received") {
            checkKeys(v, path, {"type", "event"});
            c.kind = ConditionKind::EventReceived;
            if (!requireString(v, "event", path, c.event)) return std::nullopt;
        } else if (type == "action-succeeded") {
            checkKeys(v, path, {"type", "action"});
            c.kind = ConditionKind::ActionSucceeded;
            if (!requireString(v, "action", path, c.action)) return std::nullopt;
            if (!findAction(c.action)) {
                diag.error("definition.unknown_action", path + "/action", "unknown action '" + c.action + "'");
                return std::nullopt;
            }
        } else if (type == "host") {
            checkKeys(v, path, {"type", "check"});
            c.kind = ConditionKind::Host;
            if (!requireString(v, "check", path, c.check)) return std::nullopt;
        } else if (type == "all" || type == "any") {
            checkKeys(v, path, {"type", "conditions"});
            c.kind = type == "all" ? ConditionKind::All : ConditionKind::Any;
            const Value* list = v.find("conditions");
            if (!list || !list->isArray() || list->items().empty()) {
                diag.error("definition.wrong_type", path + "/conditions", "'" + type + "' needs a non-empty 'conditions' array");
                return std::nullopt;
            }
            bool ok = true;
            for (size_t i = 0; i < list->items().size(); ++i) {
                auto child = condition(list->items()[i], path + "/conditions/" + std::to_string(i), depth + 1);
                if (child) c.children.push_back(std::move(*child)); else ok = false;
            }
            if (!ok) return std::nullopt;
        } else if (type == "not") {
            checkKeys(v, path, {"type", "condition"});
            c.kind = ConditionKind::Not;
            const Value* inner = v.find("condition");
            if (!inner) { diag.error("definition.missing_property", path + "/condition", "'not' needs a 'condition'"); return std::nullopt; }
            auto child = condition(*inner, path + "/condition", depth + 1);
            if (!child) return std::nullopt;
            c.children.push_back(std::move(*child));
        } else {
            diag.error("definition.unknown_condition", path + "/type", "unknown condition type '" + type + "'");
            return std::nullopt;
        }
        return c;
    }

    bool actionArgsOk(const ActionSpec& action, const std::string& path) {
        const ActionInfo* info = findAction(action.id);
        bool ok = true;
        std::string required = info->requiredArgs;
        size_t start = 0;
        while (start <= required.size()) {
            const size_t comma = required.find(',', start);
            const std::string name = required.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
            if (!name.empty() && !action.args.has(name)) {
                diag.error("definition.missing_argument", path + "/args/" + name, "action '" + action.id + "' needs argument '" + name + "'");
                ok = false;
            }
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
        return ok;
    }

    void actions(const Value* list, const std::string& path, std::vector<ActionSpec>& out, int maxRisk) {
        if (!list) return;
        if (!list->isArray()) { diag.error("definition.wrong_type", path, "expected an array of actions"); return; }
        for (size_t i = 0; i < list->items().size(); ++i) {
            const Value& item = list->items()[i];
            const std::string p = path + "/" + std::to_string(i);
            if (!item.isObject()) { diag.error("definition.wrong_type", p, "an action must be an object"); continue; }
            checkKeys(item, p, {"action", "args"});
            ActionSpec spec;
            if (!requireString(item, "action", p, spec.id)) continue;
            const ActionInfo* info = findAction(spec.id);
            if (!info) { diag.error("definition.unknown_action", p + "/action", "unknown action '" + spec.id + "'"); continue; }
            if (const Value* args = item.find("args")) {
                if (!args->isObject()) { diag.error("definition.wrong_type", p + "/args", "'args' must be an object"); continue; }
                spec.args = *args;
            }
            if (info->risk > maxRisk) {
                diag.error("definition.action_risk", p + "/action", "action '" + spec.id + "' has risk " + std::to_string(info->risk) + " and is not allowed here");
                continue;
            }
            if (actionArgsOk(spec, p)) out.push_back(std::move(spec));
        }
    }

    void step(const Value& v, const std::string& path, Step& s) {
        if (!v.isObject()) { diag.error("definition.wrong_type", path, "a step must be an object"); return; }
        checkKeys(v, path, {"id", "title", "description", "hint", "highlight", "requires", "goal", "show", "doIt", "next", "levels"});
        if (requireString(v, "id", path, s.id) && !validId(s.id)) {
            diag.error("definition.invalid_id", path + "/id", "step id '" + s.id + "' must match ^[a-z0-9][a-z0-9._-]*$");
        }
        requireString(v, "title", path, s.title);
        requireString(v, "description", path, s.description, false);
        requireString(v, "hint", path, s.hint, false);
        requireString(v, "highlight", path, s.highlight, false);
        if (const Value* req = v.find("requires")) {
            if (!req->isArray()) diag.error("definition.wrong_type", path + "/requires", "'requires' must be an array of capability ids");
            else for (size_t i = 0; i < req->items().size(); ++i) {
                const Value& c = req->items()[i];
                if (!c.isString() || !isKnownCapability(c.asString())) {
                    diag.error("definition.unknown_capability", path + "/requires/" + std::to_string(i), "unknown capability");
                } else s.requires_.push_back(c.asString());
            }
        }
        if (const Value* lv = v.find("levels")) {
            if (!lv->isArray()) diag.error("definition.wrong_type", path + "/levels", "'levels' must be an array of learner levels");
            else for (size_t i = 0; i < lv->items().size(); ++i) {
                const auto parsed = lv->items()[i].isString() ? parseLevel(lv->items()[i].asString()) : std::nullopt;
                if (!parsed) diag.error("definition.unknown_level", path + "/levels/" + std::to_string(i), "level must be beginner, intermediate or advanced");
                else s.levels.push_back(*parsed);
            }
        }
        if (const Value* goal = v.find("goal")) s.goal = condition(*goal, path + "/goal", 0);
        actions(v.find("show"), path + "/show", s.show, 1);
        actions(v.find("doIt"), path + "/doIt", s.doIt, 4);
        if (const Value* next = v.find("next")) {
            if (next->isString()) {
                s.next.push_back({std::nullopt, next->asString()});
            } else if (next->isArray()) {
                for (size_t i = 0; i < next->items().size(); ++i) {
                    const Value& b = next->items()[i];
                    const std::string p = path + "/next/" + std::to_string(i);
                    if (!b.isObject()) { diag.error("definition.wrong_type", p, "a branch must be an object"); continue; }
                    checkKeys(b, p, {"when", "goto"});
                    Branch branch;
                    if (!requireString(b, "goto", p, branch.target)) continue;
                    if (const Value* when = b.find("when")) {
                        branch.when = condition(*when, p + "/when", 0);
                        if (!branch.when) continue;
                    }
                    s.next.push_back(std::move(branch));
                }
            } else diag.error("definition.wrong_type", path + "/next", "'next' must be a step id or an array of branches");
        }
    }

    std::optional<Tutorial> tutorial(const Value& doc) {
        if (!doc.isObject()) { diag.error("definition.wrong_type", "", "the tutorial document must be an object"); return std::nullopt; }
        checkKeys(doc, "", {"$schema", "schemaVersion", "id", "title", "description", "version", "onAlreadyDone", "steps"});
        Tutorial t;
        if (requireString(doc, "schemaVersion", "", t.schemaVersion) && t.schemaVersion != kSchemaVersion) {
            diag.error("definition.schema_version", "/schemaVersion", "unsupported schemaVersion '" + t.schemaVersion + "' (this core reads " + kSchemaVersion + ")");
        }
        if (requireString(doc, "id", "", t.id) && !validId(t.id)) diag.error("definition.invalid_id", "/id", "tutorial id must match ^[a-z0-9][a-z0-9._-]*$");
        requireString(doc, "title", "", t.title);
        requireString(doc, "description", "", t.description, false);
        requireString(doc, "version", "", t.version, false);
        std::string onAlreadyDone;
        if (requireString(doc, "onAlreadyDone", "", onAlreadyDone, false)) {
            if (onAlreadyDone == "advance") t.onAlreadyDone = OnAlreadyDone::Advance;
            else if (onAlreadyDone != "confirm") diag.error("definition.invalid_value", "/onAlreadyDone", "'onAlreadyDone' must be confirm or advance");
        }
        const Value* steps = doc.find("steps");
        if (!steps || !steps->isArray() || steps->items().empty()) {
            diag.error("definition.missing_property", "/steps", "'steps' must be a non-empty array");
            return std::nullopt;
        }
        t.steps.resize(steps->items().size());
        for (size_t i = 0; i < steps->items().size(); ++i) step(steps->items()[i], "/steps/" + std::to_string(i), t.steps[i]);

        std::set<std::string> seen;
        for (size_t i = 0; i < t.steps.size(); ++i) {
            if (!t.steps[i].id.empty() && !seen.insert(t.steps[i].id).second) {
                diag.error("definition.duplicate_step", "/steps/" + std::to_string(i) + "/id", "duplicate step id '" + t.steps[i].id + "'");
            }
        }
        for (size_t i = 0; i < t.steps.size(); ++i) {
            for (size_t b = 0; b < t.steps[i].next.size(); ++b) {
                const std::string& target = t.steps[i].next[b].target;
                if (target != "$end" && t.indexOf(target) < 0) {
                    diag.error("definition.unknown_target", "/steps/" + std::to_string(i) + "/next/" + std::to_string(b) + "/goto", "unknown step '" + target + "'");
                }
            }
        }
        if (diag.hasErrors()) return std::nullopt;
        return t;
    }
};

} // namespace

const char* toString(Level l) {
    switch (l) {
        case Level::Beginner: return "beginner";
        case Level::Intermediate: return "intermediate";
        case Level::Advanced: return "advanced";
    }
    return "beginner";
}

std::optional<Level> parseLevel(std::string_view s) {
    if (s == "beginner") return Level::Beginner;
    if (s == "intermediate") return Level::Intermediate;
    if (s == "advanced") return Level::Advanced;
    return std::nullopt;
}

std::optional<Tutorial> loadTutorialDocument(const json::Value& document, Diagnostics& diagnostics) {
    return Loader{diagnostics}.tutorial(document);
}

std::optional<Tutorial> loadTutorial(std::string_view jsonText, Diagnostics& diagnostics) {
    json::ParseError error;
    auto doc = json::parse(jsonText, error);
    if (!doc) {
        diagnostics.error("definition.parse", "", "JSON error at line " + std::to_string(error.line) + ", column " + std::to_string(error.column) + ": " + error.message);
        return std::nullopt;
    }
    return loadTutorialDocument(*doc, diagnostics);
}

} // namespace tutorlume::tutorial
