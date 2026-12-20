// Tutorlume - typed tutorial model, diagnostics, action catalog and definition loader.
#pragma once

#include "json.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tutorlume::tutorial {

inline constexpr const char* kCoreVersion = "0.2.0";
inline constexpr const char* kSchemaVersion = "1.0";

// ---- Diagnostics ---------------------------------------------------------------------------------

enum class Severity { Info, Warning, Error };

struct Diagnostic {
    std::string code;    // stable machine readable identifier, e.g. "definition.unknown_action"
    Severity severity = Severity::Error;
    std::string path;    // JSON pointer into the definition, or a runtime location
    std::string message;
};

class Diagnostics {
public:
    void add(std::string code, Severity severity, std::string path, std::string message) {
        items_.push_back({std::move(code), severity, std::move(path), std::move(message)});
    }
    void error(std::string code, std::string path, std::string message) { add(std::move(code), Severity::Error, std::move(path), std::move(message)); }
    void warning(std::string code, std::string path, std::string message) { add(std::move(code), Severity::Warning, std::move(path), std::move(message)); }
    bool hasErrors() const {
        for (const auto& d : items_) if (d.severity == Severity::Error) return true;
        return false;
    }
    bool contains(std::string_view code) const {
        for (const auto& d : items_) if (d.code == code) return true;
        return false;
    }
    const std::vector<Diagnostic>& items() const { return items_; }
    void clear() { items_.clear(); }

private:
    std::vector<Diagnostic> items_;
};

// ---- Capabilities --------------------------------------------------------------------------------

enum class Support { Unsupported, Emulated, Partial, Native };

const char* toString(Support s);
std::optional<Support> parseSupport(std::string_view s);
bool isKnownCapability(std::string_view id);

// ---- Action catalog ------------------------------------------------------------------------------

// Risk levels from ACTION_SECURITY.md: 0 show, 1 select, 2 add, 3 modify, 4 overwrite/delete.
struct ActionInfo {
    const char* id;
    int risk;
    const char* requiredArgs; // comma separated top-level argument names
};

const ActionInfo* findAction(std::string_view id);
const std::vector<ActionInfo>& actionCatalog();

struct ActionSpec {
    std::string id;
    json::Value args = json::Value::object();
};

// ---- Conditions ----------------------------------------------------------------------------------

struct ObjectRef {
    std::string name;
    std::string objectType; // optional narrowing, empty = any
};

enum class ConditionKind {
    Manual,
    SelectionMatches,
    ObjectExists,
    ComponentExists,
    PropertyEquals,
    PropertyChanged,
    EventReceived,
    ActionSucceeded,
    Host,
    All,
    Any,
    Not
};

struct Condition {
    ConditionKind kind = ConditionKind::Manual;
    ObjectRef object;
    std::string component;
    std::string property;
    std::string event;
    std::string action;
    std::string check; // Host conditions: a name the host application understands
    json::Value value;
    std::vector<Condition> children;
};

// ---- Tutorial ------------------------------------------------------------------------------------

struct Branch {
    std::optional<Condition> when; // empty = unconditional
    std::string target;            // step id, or "$end"
};

// Learner level: a step may list the levels it is meant for; an empty list means every level.
enum class Level { Beginner, Intermediate, Advanced };
const char* toString(Level l);
std::optional<Level> parseLevel(std::string_view s);

struct LearnerProfile {
    Level level = Level::Beginner;
    bool showHints = true;
};

// Texts the runtime itself produces. A string table can replace them (see localization.hpp).
struct Messages {
    std::string manualFallback = "This editor cannot verify this step automatically. Confirm it when you are done.";
    std::string manualOnly = "This step has to be done by hand.";
    std::string actionCancelled = "Automatic action cancelled.";
    std::string actionFailed = "The automatic action failed:";
    std::string endlessLoop = "The tutorial was stopped because it never ends.";
    std::string alreadyDone = "Already done in your project. Read this step, then press Confirm step to continue.";
};

// What a step does when its goal already holds the moment it is shown (see docs/CORE_CONTRACTS.md).
enum class OnAlreadyDone {
    Confirm, // show it with the alreadyDone notice and wait for step.confirm (default)
    Advance  // complete it at once, as cores before 0.2 did
};

struct Step {
    std::string id;
    std::string title;
    std::string description;
    std::string hint;
    std::string highlight;                // semantic element id, e.g. "editor.hierarchy"
    std::vector<std::string> requires_;   // capability ids this step needs
    std::optional<Condition> goal;        // empty = manual (completed by step.confirm)
    std::vector<ActionSpec> show;         // "Show me": risk <= 1 only
    std::vector<ActionSpec> doIt;         // "Do it for me"
    std::vector<Branch> next;             // empty = continue with the next step in order
    std::vector<Level> levels;            // empty = shown to every learner level

    bool isFor(Level level) const {
        if (levels.empty()) return true;
        for (Level l : levels) if (l == level) return true;
        return false;
    }
};

struct Tutorial {
    std::string schemaVersion;
    std::string id;
    std::string title;
    std::string description;
    std::string version;
    std::vector<Step> steps;
    Messages messages;
    OnAlreadyDone onAlreadyDone = OnAlreadyDone::Confirm;

    int indexOf(std::string_view stepId) const {
        for (size_t i = 0; i < steps.size(); ++i) if (steps[i].id == stepId) return static_cast<int>(i);
        return -1;
    }
};

// Parses, validates and converts a tutorial document. Returns nothing when diagnostics hold errors.
std::optional<Tutorial> loadTutorial(std::string_view jsonText, Diagnostics& diagnostics);
std::optional<Tutorial> loadTutorialDocument(const json::Value& document, Diagnostics& diagnostics);

} // namespace tutorlume::tutorial
