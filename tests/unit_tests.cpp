#include "tutorlume/tutorial/localization.hpp"
#include "tutorlume/tutorial/sim_editor.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

using namespace tutorlume::tutorial;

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
        {"unknown onAlreadyDone", R"({"schemaVersion":"1.0","id":"t","title":"T","onAlreadyDone":"later","steps":[{"id":"a","title":"A"}]})", "definition.invalid_value"},
        {"onAlreadyDone not a string", R"({"schemaVersion":"1.0","id":"t","title":"T","onAlreadyDone":true,"steps":[{"id":"a","title":"A"}]})", "definition.wrong_type"},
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
    CHECK(condition && condition->find("oneOf") && condition->find("oneOf")->items().size() == 12);
}

static json::Value parseOrFail(const std::string& text) {
    json::ParseError e;
    auto v = json::parse(text, e);
    CHECK(v.has_value());
    return v ? *v : json::Value::object();
}

static void localizationTests() {
    std::optional<Tutorial> t;
    load(read("examples/first-object.tutorial.json"), &t);
    Diagnostics d;
    // The test-only pseudo-locale (en-XA) fixture: English marked with a "[XA] " prefix.
    const json::Value xa = parseOrFail(read("tests/fixtures/strings/first-object.en-XA.strings.json"));
    CHECK(applyStrings(*t, xa, d) && !d.hasErrors() && !d.contains("l10n.untranslated_step"));
    CHECK(t->title == "[XA] Create your first object and add a component");
    CHECK(t->steps[0].title == "[XA] Create an object named Player");
    CHECK(t->steps[0].id == "create-object"); // ids never change

    // The localized text reaches the host through the runtime, including the runtime's own messages.
    SimEditor sim;
    Runtime rt(*t, sim);
    rt.start();
    bool shown = false;
    for (const auto& c : rt.tick()) shown = shown || (c.kind == UiCommand::Kind::StepShown && c.text == "[XA] Create an object named Player");
    CHECK(shown);
    CHECK(t->messages.manualOnly == "[XA] This step has to be done by hand.");
    CHECK(t->messages.manualFallback == "[XA] This editor cannot verify this step automatically. Confirm it when you are done.");
    CHECK(t->messages.alreadyDone == "[XA] Already done in your project. Read this step, then press Confirm step to continue.");
    CHECK(!d.hasErrors());

    // A partial table only replaces what it holds and reports the rest.
    std::optional<Tutorial> t2;
    load(read("examples/first-object.tutorial.json"), &t2);
    Diagnostics d2;
    const json::Value partial = parseOrFail(R"({"schemaVersion":"1.0","kind":"strings","tutorialId":"first-object","locale":"fr","steps":{"select-object":{"title":"[test] Select Player"},"ghost":{"title":"x"}}})");
    CHECK(applyStrings(*t2, partial, d2));
    CHECK(t2->steps[1].title == "[test] Select Player" && t2->steps[1].description == "Click Player in the hierarchy so the inspector shows it.");
    CHECK(d2.contains("l10n.unknown_step") && d2.contains("l10n.untranslated_step"));

    // Tables for another tutorial or of the wrong kind are refused and change nothing.
    Diagnostics d3;
    CHECK(!applyStrings(*t2, parseOrFail(R"({"schemaVersion":"1.0","kind":"strings","tutorialId":"other","locale":"en-XA"})"), d3) && d3.contains("l10n.wrong_tutorial"));
    CHECK(!applyStrings(*t2, parseOrFail(R"({"schemaVersion":"1.0","kind":"tutorial"})"), d3) && d3.contains("l10n.wrong_document"));
    Diagnostics d4;
    CHECK(applyStrings(*t2, parseOrFail(R"({"schemaVersion":"1.0","kind":"strings","tutorialId":"first-object","locale":"en-XA","title":5})"), d4) && d4.contains("l10n.wrong_type"));

    // Locale negotiation.
    const std::vector<std::string> have = {"en", "en-XA", "pt-BR", "fr-CA"};
    CHECK(chooseLocale("en-xa", have, "en") == "en-XA");
    CHECK(chooseLocale("en-XA", have, "en") == "en-XA");
    CHECK(chooseLocale("pt_br", have, "en") == "pt-BR");
    CHECK(chooseLocale("pt-PT", have, "en") == "pt-BR");
    CHECK(chooseLocale("fr", have, "en") == "fr-CA");
    CHECK(chooseLocale("de", have, "en") == "en");
    CHECK(chooseLocale("", have, "en") == "en");
}

static void profileTests() {
    std::optional<Tutorial> t;
    load(read("examples/levels.tutorial.json"), &t);
    auto run = [&](Level level, bool hints) {
        SimEditor sim;
        Runtime rt(*t, sim);
        rt.setProfile({level, hints});
        rt.start();
        std::vector<UiCommand> commands = rt.tick();
        rt.post({"step.confirm", json::Value::object()});
        for (auto& c : rt.tick()) commands.push_back(c);
        std::string shown;
        bool hint = false;
        for (const auto& c : commands) {
            if (c.kind == UiCommand::Kind::StepShown) shown += c.stepId + ",";
            if (c.kind == UiCommand::Kind::Hint) hint = true;
        }
        return std::make_pair(shown, hint);
    };
    CHECK(run(Level::Beginner, true).first == "welcome,tour-hierarchy,");
    CHECK(run(Level::Advanced, true).first == "welcome,shortcut,");
    CHECK(run(Level::Intermediate, true).first == "welcome,shortcut,");
    CHECK(run(Level::Beginner, true).second && !run(Level::Beginner, false).second);

    // Skipped steps are recorded and survive save and restore.
    SimEditor sim;
    Runtime rt(*t, sim);
    rt.setProfile({Level::Advanced, false});
    rt.start();
    rt.post({"step.confirm", json::Value::object()});
    rt.tick();
    CHECK(rt.stepState("tour-hierarchy") == StepState::Skipped && rt.currentStepId() == "shortcut");
    const json::Value saved = rt.save();
    Runtime again(*t, sim);
    again.setProfile({Level::Advanced, false}); // the profile is a host preference: it is not part of the saved progress
    CHECK(again.restore(saved) && again.profile().level == Level::Advanced && !again.profile().showHints);
    CHECK(again.currentStepId() == "shortcut");

    // A tutorial where every remaining step is for another level simply completes.
    Diagnostics d;
    auto only = loadTutorial(R"({"schemaVersion":"1.0","id":"x","title":"X","steps":[{"id":"a","title":"A","levels":["advanced"]}]})", d);
    CHECK(only.has_value());
    SimEditor sim2;
    Runtime r2(*only, sim2);
    r2.start();
    CHECK(r2.session() == SessionState::Completed);

    // Unknown levels are rejected by the loader.
    Diagnostics d2;
    CHECK(!loadTutorial(R"({"schemaVersion":"1.0","id":"x","title":"X","steps":[{"id":"a","title":"A","levels":["expert"]}]})", d2) && d2.contains("definition.unknown_level"));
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

// A step whose goal already holds when it is shown waits for step.confirm unless the tutorial says "advance".
static void alreadyDoneTests() {
    std::optional<Tutorial> t;
    CHECK(!load(read("examples/first-object.tutorial.json"), &t).hasErrors() && t->onAlreadyDone == OnAlreadyDone::Confirm);
    SimEditor sim;
    sim.create("Player", "GameObject");
    sim.takeEvents();
    Runtime rt(*t, sim);
    rt.start();
    bool notice = false;
    for (const auto& c : rt.tick()) notice = notice || (c.kind == UiCommand::Kind::Notice && c.text == t->messages.alreadyDone);
    CHECK(notice && rt.alreadyDone() && rt.currentStepId() == "create-object");
    const json::Value saved = rt.save();
    CHECK(saved.find("alreadyDone") && saved.find("alreadyDone")->asBool());

    // Progress saved by an older core (no "alreadyDone") resumes the step with normal detection, which completes it.
    json::Value old = saved;
    old.set("alreadyDone", json::Value());
    Runtime resumed(*t, sim);
    CHECK(resumed.restore(old) && !resumed.alreadyDone());
    resumed.tick();
    CHECK(resumed.currentStepId() == "select-object");

    std::optional<Tutorial> advance;
    CHECK(!load(R"({"schemaVersion":"1.0","id":"x","title":"X","onAlreadyDone":"advance","steps":[{"id":"a","title":"A",
        "goal":{"type":"object-exists","object":{"name":"Player"}}},{"id":"b","title":"B"}]})", &advance).hasErrors());
    CHECK(advance && advance->onAlreadyDone == OnAlreadyDone::Advance);
    Runtime fast(*advance, sim);
    fast.start();
    fast.tick();
    CHECK(fast.currentStepId() == "b" && !fast.alreadyDone());
}

// "host" goals and "host.run" actions are answered by the application that embeds the engine.
static void hostTests() {
    struct HostSim : SimEditor {
        bool done = false;
        bool hostCheck(const std::string& name) override { return name == "app.done" && done; }
        ActionResult execute(const ActionSpec& a) override {
            if (a.id != "host.run") return SimEditor::execute(a);
            done = a.args.getString("name") == "app.finish";
            return {done, done ? "" : "unknown"};
        }
    };
    std::optional<Tutorial> t;
    const Diagnostics d = load(R"({"schemaVersion":"1.0","id":"host","title":"Host","steps":[{"id":"a","title":"A",
        "goal":{"type":"host","check":"app.done"},"doIt":[{"action":"host.run","args":{"name":"app.finish"}}]}]})", &t);
    CHECK(!d.hasErrors() && t.has_value());
    HostSim sim;
    Runtime runtime(*t, sim);
    runtime.start();
    runtime.tick();
    CHECK(!sim.done && runtime.session() == SessionState::Running);
    CHECK(runtime.doItForMe() == ActionOutcome::Executed);
    runtime.tick();
    CHECK(sim.done && runtime.session() == SessionState::Completed);
}

int main() {
    jsonTests();
    loaderTests();
    schemaConsistency();
    runtimeTests();
    localizationTests();
    profileTests();
    simTests();
    hostTests();
    alreadyDoneTests();
    std::cout << g_passed << " checks passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
