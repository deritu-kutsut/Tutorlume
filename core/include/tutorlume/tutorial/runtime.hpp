// Tutorlume - editor adapter contract and the tutorial runtime (state machine).
#pragma once

#include "model.hpp"

#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace tutorlume::tutorial {

// ---- Adapter contract (see docs/CORE_CONTRACTS.md) -----------------------------------------------

enum class ResolutionStatus { Found, NotFound, Ambiguous, Unavailable, Unsupported };

struct Resolution {
    ResolutionStatus status = ResolutionStatus::NotFound;
    std::string handle;     // opaque, stable while the object exists
    float confidence = 0.f; // 0..1
    std::string diagnostic;
};

struct ActionResult {
    bool ok = false;
    std::string error;
};

class EditorAdapter {
public:
    virtual ~EditorAdapter() = default;
    virtual std::string name() const = 0;
    virtual std::map<std::string, Support> capabilities() const = 0;
    virtual Resolution resolveObject(const ObjectRef& ref) = 0;
    virtual std::string selection() = 0; // handle of the selected object, empty = nothing
    virtual bool hasComponent(const std::string& handle, const std::string& component) = 0;
    virtual std::optional<json::Value> getProperty(const std::string& handle, const std::string& component, const std::string& property) = 0;
    virtual ActionResult execute(const ActionSpec& action) = 0;
    // A named condition of the host application (the "host" goal type). Unknown names are false.
    virtual bool hostCheck(const std::string& name) { (void)name; return false; }
};

// ---- Runtime -------------------------------------------------------------------------------------

enum class SessionState { Idle, Running, Completed, Failed };
enum class StepState { Pending, WaitingForDetection, Completed, Skipped };
enum class ActionOutcome { Executed, NeedsConfirmation, Denied, Failed, Unsupported };

const char* toString(SessionState s);
const char* toString(StepState s);
const char* toString(ActionOutcome o);

struct Event {
    std::string type;
    json::Value payload = json::Value::object();
};

struct UiCommand {
    enum class Kind { StepShown, Highlight, ClearHighlight, Hint, StepCompleted, TutorialCompleted, TutorialFailed, ConfirmationNeeded, Notice };
    Kind kind = Kind::Notice;
    std::string stepId;
    std::string text;    // title, hint, notice or action description depending on the kind
    std::string element; // semantic element id for Highlight
    int index = 0;       // 1-based step number for StepShown
    int total = 0;
};
const char* toString(UiCommand::Kind k);

struct Policy {
    int autoMaxRisk = 2;           // actions above this risk need confirmation; risk 4 always does
    size_t maxQueuedEvents = 1024; // events beyond this are dropped with a diagnostic
    size_t maxTransitions = 10000; // protects against endless branch loops
};

class Runtime {
public:
    Runtime(Tutorial tutorial, EditorAdapter& adapter, Policy policy = {});

    bool start();   // Idle -> Running at the first step
    void restart(); // reset all progress and start again
    void post(Event event);
    std::vector<UiCommand> tick();

    ActionOutcome showMe();
    ActionOutcome doItForMe();
    ActionOutcome confirmAction(bool accept);
    void skip();

    SessionState session() const { return session_; }
    const Tutorial& tutorial() const { return tutorial_; }
    int currentIndex() const { return current_; }
    std::string currentStepId() const { return current_ >= 0 ? tutorial_.steps[static_cast<size_t>(current_)].id : std::string(); }
    StepState stepState(const std::string& stepId) const;
    StepState currentStepState() const { return current_ >= 0 ? states_[static_cast<size_t>(current_)] : StepState::Pending; }
    bool manualFallback() const { return manualFallback_; }
    // The current step's goal already held when it was shown, so it waits for step.confirm (see onAlreadyDone).
    bool alreadyDone() const { return alreadyDone_; }
    bool awaitingConfirmation() const { return pending_ >= 0; }
    Diagnostics& diagnostics() { return diagnostics_; }

    // Learner profile: steps for other levels are skipped on entry; hints can be turned off.
    void setProfile(LearnerProfile profile) { profile_ = profile; }
    const LearnerProfile& profile() const { return profile_; }

    // Applies a string table (see localization.hpp). Returns false when it does not belong to this tutorial.
    bool localize(const json::Value& strings);

    json::Value save() const;
    bool restore(const json::Value& state);
    json::Value snapshot() const; // observable state used by the conformance vectors

private:
    struct History {
        std::vector<Event> events;
        std::set<std::string> actions;
        bool confirmed = false;
    };

    Support support(const std::string& capability) const;
    void enter(int index, bool fresh = true); // fresh = false only when restoring a step the learner already saw
    void settle();
    void advanceFrom(int index);
    void finish(SessionState state, const std::string& text);
    bool goalSatisfied();
    bool evaluate(const Condition& c);
    void requiredCapabilities(const Condition& c, std::set<std::string>& out) const;
    ActionOutcome runActions(const std::vector<ActionSpec>& actions, size_t from, bool firstConfirmed);
    void emit(UiCommand command) { outbox_.push_back(std::move(command)); }
    void warnOnce(const std::string& code, const std::string& path, const std::string& message);

    Tutorial tutorial_;
    EditorAdapter& adapter_;
    Policy policy_;
    LearnerProfile profile_;
    Diagnostics diagnostics_;
    std::map<std::string, Support> capabilities_;
    SessionState session_ = SessionState::Idle;
    std::vector<StepState> states_;
    int current_ = -1;
    bool manualFallback_ = false;
    bool alreadyDone_ = false;
    History history_;
    std::deque<Event> queue_;
    std::vector<UiCommand> outbox_;
    size_t transitions_ = 0;
    int pending_ = -1;         // index of the doIt action waiting for confirmation
    std::set<std::string> warned_;
};

} // namespace tutorlume::tutorial
