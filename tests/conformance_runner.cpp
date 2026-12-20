// Runs the conformance vectors in conformance/vectors against the C++ core and the simulated editor.
// Any other implementation of the engine must produce the same observable results for the same vectors.
#include "tutorlume/tutorial/sim_editor.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>

using namespace tutorlume::tutorial;
namespace fs = std::filesystem;

namespace {

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::optional<json::Value> readJson(const fs::path& path, std::string& why) {
    json::ParseError error;
    auto doc = json::parse(readFile(path), error);
    if (!doc) why = path.string() + ": " + error.message + " (line " + std::to_string(error.line) + ")";
    return doc;
}

struct Run {
    std::unique_ptr<SimEditor> sim;
    std::unique_ptr<Runtime> runtime;
    Tutorial tutorial;
    Policy policy;
    LearnerProfile profile;
    std::optional<json::Value> strings;
    std::vector<UiCommand> lastCommands;
    std::string lastOutcome;
    std::vector<std::string> errors;

    void flush() {
        for (Event& e : sim->takeEvents()) runtime->post(std::move(e));
        lastCommands = runtime->tick();
    }
    void fail(const std::string& message) { errors.push_back(message); }
};

std::string outcomeText(ActionOutcome o) { return toString(o); }

void checkExpect(Run& run, const json::Value& expect, const std::string& where) {
    const json::Value snap = run.runtime->snapshot();
    auto sameString = [&](const char* key, const std::string& actual) {
        if (const json::Value* v = expect.find(key)) if (v->asString() != actual) run.fail(where + ": " + key + " expected '" + v->asString() + "' but was '" + actual + "'");
    };
    sameString("session", snap.getString("session"));
    sameString("step", snap.getString("step"));
    sameString("stepState", snap.getString("stepState"));
    sameString("outcome", run.lastOutcome);
    if (const json::Value* v = expect.find("manualFallback")) if (v->asBool() != snap.find("manualFallback")->asBool()) run.fail(where + ": manualFallback mismatch");
    if (const json::Value* v = expect.find("awaitingConfirmation")) if (v->asBool() != snap.find("awaitingConfirmation")->asBool()) run.fail(where + ": awaitingConfirmation mismatch");
    if (const json::Value* v = expect.find("alreadyDone")) if (v->asBool() != snap.find("alreadyDone")->asBool()) run.fail(where + ": alreadyDone mismatch");
    if (const json::Value* steps = expect.find("steps")) {
        for (const auto& m : steps->members()) {
            const std::string actual = snap.find("steps")->getString(m.first);
            if (actual != m.second.asString()) run.fail(where + ": step '" + m.first + "' expected " + m.second.asString() + " but was " + actual);
        }
    }
    if (const json::Value* codes = expect.find("diagnostics")) {
        for (const auto& c : codes->items()) if (!run.runtime->diagnostics().contains(c.asString())) run.fail(where + ": missing diagnostic " + c.asString());
    }
    // stepText / hint / notice: the text of the last such command of this operation; "" when none was emitted.
    auto lastText = [&](UiCommand::Kind kind) { std::string text; for (const UiCommand& c : run.lastCommands) if (c.kind == kind) text = c.text; return text; };
    sameString("stepText", lastText(UiCommand::Kind::StepShown));
    sameString("hint", lastText(UiCommand::Kind::Hint));
    sameString("notice", lastText(UiCommand::Kind::Notice));
    if (const json::Value* kinds = expect.find("commands")) {
        // The listed kinds must appear in this order (other commands may sit in between).
        size_t at = 0;
        for (const UiCommand& c : run.lastCommands) if (at < kinds->items().size() && kinds->items()[at].asString() == toString(c.kind)) ++at;
        if (at != kinds->items().size()) run.fail(where + ": expected ui commands not produced in order");
    }
    if (const json::Value* focused = expect.find("focused")) {
        std::vector<std::string> want;
        for (const auto& f : focused->items()) want.push_back(f.asString());
        if (want != run.sim->focused()) run.fail(where + ": focused elements differ");
    }
}

// Profile and string table are host settings, so they are applied to every new runtime, restored or not.
void startRuntime(Run& run) {
    run.runtime = std::make_unique<Runtime>(run.tutorial, *run.sim, run.policy);
    run.runtime->setProfile(run.profile);
    if (run.strings) run.runtime->localize(*run.strings);
}

void applyOp(Run& run, const json::Value& op) {
    const std::string name = op.getString("op");
    const bool hold = op.find("hold") && op.find("hold")->asBool();
    run.lastOutcome.clear();
    auto value = [&](const char* key) { const json::Value* v = op.find(key); return v ? *v : json::Value(); };
    if (name == "start") run.runtime->start();
    else if (name == "restart") run.runtime->restart();
    else if (name == "tick" || name == "flush") {}
    else if (name == "sim.select") run.sim->select(op.getString("name"));
    else if (name == "sim.create") run.sim->create(op.getString("name"), op.getString("type"));
    else if (name == "sim.add_component") run.sim->addComponent(op.getString("name"), op.getString("component"));
    else if (name == "sim.set_property") run.sim->setProperty(op.getString("name"), op.getString("component"), op.getString("property"), value("value"));
    else if (name == "event") { Event e; e.type = op.getString("type"); if (const json::Value* p = op.find("payload")) e.payload = *p; run.runtime->post(std::move(e)); }
    else if (name == "step_confirm") { Event e; e.type = "step.confirm"; run.runtime->post(std::move(e)); }
    else if (name == "show_me") run.lastOutcome = outcomeText(run.runtime->showMe());
    else if (name == "do_it") run.lastOutcome = outcomeText(run.runtime->doItForMe());
    else if (name == "confirm_action") run.lastOutcome = outcomeText(run.runtime->confirmAction(op.find("accept") && op.find("accept")->asBool()));
    else if (name == "skip") run.runtime->skip();
    else if (name == "save_restore") {
        const json::Value saved = run.runtime->save();
        startRuntime(run);
        if (!run.runtime->restore(saved)) run.fail("restore failed");
    } else run.fail("unknown op '" + name + "'");
    if (!hold) run.flush();
}

bool runVector(const fs::path& file, std::vector<std::string>& errors) {
    std::string why;
    auto doc = readJson(file, why);
    if (!doc) { errors.push_back(why); return false; }
    Diagnostics diagnostics;
    std::optional<Tutorial> tutorial;
    if (const json::Value* inline_ = doc->find("tutorial")) tutorial = loadTutorialDocument(*inline_, diagnostics);
    else {
        auto tdoc = readJson(file.parent_path() / doc->getString("tutorialFile"), why);
        if (!tdoc) { errors.push_back(why); return false; }
        tutorial = loadTutorialDocument(*tdoc, diagnostics);
    }
    if (!tutorial) {
        for (const auto& d : diagnostics.items()) errors.push_back(d.code + " " + d.path + " " + d.message);
        return false;
    }
    Run run;
    run.tutorial = *tutorial;
    if (const json::Value* p = doc->find("policy")) run.policy.autoMaxRisk = static_cast<int>(p->find("autoMaxRisk") ? p->find("autoMaxRisk")->asNumber() : 2);
    if (const json::Value* p = doc->find("profile")) {
        const std::string level = p->getString("level");
        if (level == "intermediate") run.profile.level = Level::Intermediate;
        else if (level == "advanced") run.profile.level = Level::Advanced;
        if (const json::Value* h = p->find("showHints")) run.profile.showHints = h->asBool();
    }
    if (const json::Value* s = doc->find("strings")) run.strings = *s;
    run.sim = std::make_unique<SimEditor>(SimEditor::fromJson(*doc->find("sim")));
    startRuntime(run);
    size_t index = 0;
    for (const json::Value& op : doc->find("steps")->items()) {
        const std::string where = file.stem().string() + " step " + std::to_string(++index) + " (" + op.getString("op") + ")";
        applyOp(run, op);
        if (const json::Value* expect = op.find("expect")) checkExpect(run, *expect, where);
    }
    for (auto& e : run.errors) errors.push_back(e);
    return run.errors.empty();
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "usage: rte_conformance <vectors dir>\n"; return 2; }
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(argv[1])) if (entry.path().extension() == ".json") files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    int failed = 0;
    for (const auto& file : files) {
        std::vector<std::string> errors;
        const bool ok = runVector(file, errors);
        std::cout << (ok ? "ok   " : "FAIL ") << file.stem().string() << "\n";
        for (const auto& e : errors) std::cout << "       " << e << "\n";
        if (!ok) ++failed;
    }
    std::cout << (files.size() - static_cast<size_t>(failed)) << "/" << files.size() << " vectors passed\n";
    return failed == 0 && !files.empty() ? 0 : 1;
}
