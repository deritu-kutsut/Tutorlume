#include "tutorlume/tutorial/localization.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace tutorlume::tutorial {

namespace {

std::string normalize(const std::string& locale) {
    std::string out;
    for (char c : locale) out += c == '_' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string language(const std::string& normalized) { return normalized.substr(0, normalized.find('-')); }

bool setText(const json::Value& table, const char* key, const std::string& path, std::string& target, Diagnostics& diag) {
    const json::Value* v = table.find(key);
    if (!v) return false;
    if (!v->isString()) { diag.error("l10n.wrong_type", path + "/" + key, "expected a string"); return false; }
    target = v->asString();
    return true;
}

} // namespace

bool applyStrings(Tutorial& tutorial, const json::Value& strings, Diagnostics& diag) {
    if (!strings.isObject() || strings.getString("kind") != "strings" || strings.getString("schemaVersion") != kSchemaVersion) {
        diag.error("l10n.wrong_document", "", "not a string table (expected kind 'strings' and schemaVersion " + std::string(kSchemaVersion) + ")");
        return false;
    }
    if (strings.getString("tutorialId") != tutorial.id) {
        diag.error("l10n.wrong_tutorial", "/tutorialId", "the string table belongs to tutorial '" + strings.getString("tutorialId") + "', not '" + tutorial.id + "'");
        return false;
    }
    setText(strings, "title", "", tutorial.title, diag);
    setText(strings, "description", "", tutorial.description, diag);
    if (const json::Value* messages = strings.find("messages")) {
        if (!messages->isObject()) diag.error("l10n.wrong_type", "/messages", "expected an object");
        else {
            Messages& m = tutorial.messages;
            setText(*messages, "manualFallback", "/messages", m.manualFallback, diag);
            setText(*messages, "manualOnly", "/messages", m.manualOnly, diag);
            setText(*messages, "actionCancelled", "/messages", m.actionCancelled, diag);
            setText(*messages, "actionFailed", "/messages", m.actionFailed, diag);
            setText(*messages, "endlessLoop", "/messages", m.endlessLoop, diag);
            setText(*messages, "alreadyDone", "/messages", m.alreadyDone, diag);
        }
    }
    std::set<std::string> translated;
    if (const json::Value* steps = strings.find("steps")) {
        if (!steps->isObject()) diag.error("l10n.wrong_type", "/steps", "expected an object keyed by step id");
        else for (const auto& [id, entry] : steps->members()) {
            const int index = tutorial.indexOf(id);
            if (index < 0) { diag.warning("l10n.unknown_step", "/steps/" + id, "the tutorial has no step '" + id + "'"); continue; }
            if (!entry.isObject()) { diag.error("l10n.wrong_type", "/steps/" + id, "expected an object"); continue; }
            Step& step = tutorial.steps[static_cast<size_t>(index)];
            const std::string path = "/steps/" + id;
            setText(entry, "title", path, step.title, diag);
            setText(entry, "description", path, step.description, diag);
            setText(entry, "hint", path, step.hint, diag);
            translated.insert(id);
        }
    }
    for (const Step& step : tutorial.steps) {
        if (!translated.count(step.id)) diag.add("l10n.untranslated_step", Severity::Info, "/steps/" + step.id, "step '" + step.id + "' has no translation and keeps its current text");
    }
    return true;
}

std::string chooseLocale(const std::string& requested, const std::vector<std::string>& available, const std::string& fallback) {
    const std::string want = normalize(requested);
    if (want.empty()) return fallback;
    for (const auto& a : available) if (normalize(a) == want) return a;
    const std::string lang = language(want);
    for (const auto& a : available) if (normalize(a) == lang) return a;
    for (const auto& a : available) if (language(normalize(a)) == lang) return a;
    return fallback;
}

} // namespace tutorlume::tutorial
