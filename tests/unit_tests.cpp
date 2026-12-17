#include "ruvyxo/tutorial/sim_editor.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

using namespace ruvyxo::tutorial;

static int g_failed = 0;
static int g_passed = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failed; std::cout << "FAIL " << #cond << " (" << __FILE__ << ":" << __LINE__ << ")\n"; } else ++g_passed; } while (0)

static std::string read(const std::string& relative) {
    std::ifstream in(std::string(RTE_SOURCE_DIR) + "/" + relative, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static void jsonTests() {
    json::ParseError e;
    auto v = json::parse(R"({"a":[1,2.5,-3e2,true,null],"s":"x\n\u00e9\ud83d\ude00"})", e);
    CHECK(v.has_value());
    CHECK(v->find("a")->items().size() == 5);
    CHECK(v->find("a")->items()[2].asNumber() == -300);
    CHECK(v->getString("s") == "x\n\xC3\xA9\xF0\x9F\x98\x80");
    auto again = json::parse(json::stringify(*v), e);
    CHECK(again && *again == *v);
    CHECK(json::stringify(json::Value(3)) == "3" && json::stringify(json::Value(0.5)) == "0.5");
    const char* bad[] = {"", "{", "[1,]", "{\"a\":1,\"a\":2}", "{\"a\" 1}", "\"abc", "01", "[1] x", "\"\\ud800\"", "tru", "\"\t\""};
    for (const char* text : bad) { json::ParseError err; CHECK(!json::parse(text, err).has_value() && err.line >= 1); }
    std::string deep(200, '[');
    json::ParseError err;
    CHECK(!json::parse(deep, err).has_value());
    auto a = json::parse(R"({"x":1,"y":2})", e), b = json::parse(R"({"y":2,"x":1})", e);
    CHECK(*a == *b);
}

static Diagnostics load(const std::string& text, std::optional<Tutorial>* out = nullptr) {
    Diagnostics d;
    auto t = loadTutorial(text, d);
    if (out) *out = t;
    return d;
}

static void loaderTests() {
    std::optional<Tutorial> t;
    auto d = load(read("examples/first-object.tutorial.json"), &t);
    CHECK(t && !d.hasErrors() && t->steps.size() == 5);
    CHECK(t->steps[3].doIt.size() == 1 && t->steps[3].goal->kind == ConditionKind::PropertyEquals);

    const std::string head = R"({"schemaVersion":"1.0","id":"t","title":"T","steps":[)";
    struct Case { const char* name; std::string doc; const char* code; };
    const Case cases[] = {
        {"not json", "{", "definition.parse"},
        {"missing steps", R"({"schemaVersion":"1.0","id":"t","title":"T"})", "definition.missing_property"},
        {"wrong schema version", R"({"schemaVersion":"2.0","id":"t","title":"T","steps":[{"id":"a","title":"A"}]})", "definition.schema_version"},
        {"bad id", R"({"schemaVersion":"1.0","id":"Bad Id","title":"T","steps":[{"id":"a","title":"A"}]})", "definition.invalid_id"},
        {"unknown root key", R"({"schemaVersion":"1.0","id":"t","title":"T","extra":1,"steps":[{"id":"a","title":"A"}]})", "definition.unknown_key"},
        {"duplicate step", head + R"({"id":"a","title":"A"},{"id":"a","title":"B"}]})", "definition.duplicate_step"},
        {"unknown goto", head + R"({"id":"a","title":"A","next":"zzz"}]})", "definition.unknown_target"},
        {"unknown action", head + R"({"id":"a","title":"A","doIt":[{"action":"editor.format_disk"}]}]})", "definition.unknown_action"},
        {"missing argument", head + R"({"id":"a","title":"A","doIt":[{"action":"editor.add_component","args":{"object":{"name":"x"}}}]}]})", "definition.missing_argument"},
        {"show risk too high", head + R"({"id":"a","title":"A","show":[{"action":"editor.create_object","args":{"name":"x"}}]}]})", "definition.action_risk"},
        {"unknown condition", head + R"({"id":"a","title":"A","goal":{"type":"telepathy"}}]})", "definition.unknown_condition"},
        {"empty all", head + R"({"id":"a","title":"A","goal":{"type":"all","conditions":[]}}]})", "definition.wrong_type"},
        {"unknown capability", head + R"({"id":"a","title":"A","requires":["teleport"]}]})", "definition.unknown_capability"},
        {"typo in step", head + R"({"id":"a","title":"A","gol":{"type":"manual"}}]})", "definition.unknown_key"},
    };
    for (const Case& c : cases) {
        std::optional<Tutorial> bad;
        Diagnostics diag = load(c.doc, &bad);
        const bool ok = !bad && diag.contains(c.code);
        if (!ok) std::cout << "  case: " << c.name << "\n";
        CHECK(ok);
    }
}

static void schemaConsistency() {
    // The shipped JSON Schema must list exactly the actions and condition types the loader accepts.
    json::ParseError e;
    auto schema = json::parse(read("schemas/tutorial.schema.json"), e);
    CHECK(schema.has_value());
    if (!schema) return;
    const json::Value* defs = schema->find("$defs");
    CHECK(defs != nullptr);
    if (!defs) return;
    const json::Value* actionEnum = defs->find("actionId")->find("enum");
    CHECK(actionEnum->items().size() == actionCatalog().size());
    for (const auto& info : actionCatalog()) {
        bool found = false;
        for (const auto& item : actionEnum->items()) found = found || item.asString() == info.id;
        CHECK(found);
    }
    const json::Value* condition = defs->find("condition");
    CHECK(condition && condition->find("oneOf") && condition->find("oneOf")->items().size() == 11);
}

static void runtimeTests() {
    std::optional<Tutorial> t;
    load(read("examples/first-object.tutorial.json"), &t);
    SimEditor sim;
    Runtime rt(*t, sim);
    CHECK(rt.session() == SessionState::Idle);
    CHECK(rt.start() && !rt.start());
    CHECK(rt.doItForMe() == ActionOutcome::Executed);
    CHECK(rt.confirmAction(true) == ActionOutcome::Denied); // nothing pending
    for (auto& e : sim.takeEvents()) rt.post(std::move(e));
    rt.tick();
    CHECK(rt.currentStepId() == "select-object");

    // Saved state of another tutorial is rejected; a corrupt state does not crash.
    json::Value wrong = rt.save();
    wrong.set("tutorialId", "other");
    Runtime fresh(*t, sim);
    CHECK(!fresh.restore(wrong) && fresh.diagnostics().contains("persistence.mismatch"));
    json::Value corrupt = rt.save();
    corrupt.set("steps", 3);
    CHECK(!fresh.restore(corrupt));

    // A step that vanished from the tutorial resumes at the first unfinished step.
    json::Value moved = rt.save();
    moved.set("currentStep", "deleted-step");
    Runtime resume(*t, sim);
    CHECK(resume.restore(moved) && resume.diagnostics().contains("persistence.step_missing"));
    CHECK(resume.session() == SessionState::Running);

    // The event queue is bounded.
    Policy small;
    small.maxQueuedEvents = 2;
    SimEditor sim2;
    Runtime limited(*t, sim2, small);
    limited.start();
    for (int i = 0; i < 5; ++i) limited.post({"custom.noise", json::Value::object()});
    CHECK(limited.diagnostics().contains("runtime.event_queue_full"));

    // Actions are denied once the tutorial is over.
    Runtime done(*t, sim2);
    CHECK(done.showMe() == ActionOutcome::Denied && done.doItForMe() == ActionOutcome::Denied);
}

static void simTests() {
    SimEditor sim;
    sim.create("A", "Camera");
    sim.create("A", "Light");
    CHECK(sim.resolveObject({"A", ""}).status == ResolutionStatus::Ambiguous);
    CHECK(sim.resolveObject({"A", "Light"}).status == ResolutionStatus::Found);
    CHECK(sim.resolveObject({"B", ""}).status == ResolutionStatus::NotFound);
    CHECK(!sim.select("A"));
    CHECK(sim.takeEvents().size() == 2);
}

int main() {
    jsonTests();
    loaderTests();
    schemaConsistency();
    runtimeTests();
    simTests();
    std::cout << g_passed << " checks passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
