#include "tutorlume/tutorial/runtime.hpp"
#include "tutorlume/tutorial/localization.hpp"

namespace tutorlume::tutorial {

const char* toString(SessionState s) {
    switch (s) {
        case SessionState::Idle: return "idle";
        case SessionState::Running: return "running";
        case SessionState::Completed: return "completed";
        case SessionState::Failed: return "failed";
    }
    return "idle";
}

const char* toString(StepState s) {
    switch (s) {
        case StepState::Pending: return "pending";
        case StepState::WaitingForDetection: return "waiting_for_detection";
        case StepState::Completed: return "completed";
        case StepState::Skipped: return "skipped";
    }
    return "pending";
}

const char* toString(ActionOutcome o) {
    switch (o) {
        case ActionOutcome::Executed: return "executed";
        case ActionOutcome::NeedsConfirmation: return "needs_confirmation";
        case ActionOutcome::Denied: return "denied";
        case ActionOutcome::Failed: return "failed";
        case ActionOutcome::Unsupported: return "unsupported";
    }
    return "denied";
}

const char* toString(UiCommand::Kind k) {
    switch (k) {
        case UiCommand::Kind::StepShown: return "step_shown";
        case UiCommand::Kind::Highlight: return "highlight";
        case UiCommand::Kind::ClearHighlight: return "clear_highlight";
        case UiCommand::Kind::Hint: return "hint";
        case UiCommand::Kind::StepCompleted: return "step_completed";
        case UiCommand::Kind::TutorialCompleted: return "tutorial_completed";
        case UiCommand::Kind::TutorialFailed: return "tutorial_failed";
        case UiCommand::Kind::ConfirmationNeeded: return "confirmation_needed";
        case UiCommand::Kind::Notice: return "notice";
    }
    return "notice";
}

Runtime::Runtime(Tutorial tutorial, EditorAdapter& adapter, Policy policy)
    : tutorial_(std::move(tutorial)), adapter_(adapter), policy_(policy), capabilities_(adapter.capabilities()) {
    states_.assign(tutorial_.steps.size(), StepState::Pending);
}

Support Runtime::support(const std::string& capability) const {
    auto it = capabilities_.find(capability);
    return it == capabilities_.end() ? Support::Unsupported : it->second;
}

void Runtime::warnOnce(const std::string& code, const std::string& path, const std::string& message) {
    if (warned_.insert(code + "|" + path).second) diagnostics_.warning(code, path, message);
}

StepState Runtime::stepState(const std::string& stepId) const {
    const int i = tutorial_.indexOf(stepId);
    return i < 0 ? StepState::Pending : states_[static_cast<size_t>(i)];
}

// ---- Lifecycle -----------------------------------------------------------------------------------

bool Runtime::start() {
    if (session_ != SessionState::Idle) return false;
    session_ = SessionState::Running;
    enter(0);
    return true;
}

void Runtime::restart() {
    states_.assign(tutorial_.steps.size(), StepState::Pending);
    queue_.clear();
    outbox_.clear();
    warned_.clear();
    transitions_ = 0;
    pending_ = -1;
    current_ = -1;
    session_ = SessionState::Running;
    enter(0);
}

void Runtime::post(Event event) {
    if (queue_.size() >= policy_.maxQueuedEvents) {
        warnOnce("runtime.event_queue_full", event.type, "the event queue is full, events are being dropped");
        return;
    }
    queue_.push_back(std::move(event));
}

void Runtime::finish(SessionState state, const std::string& text) {
    session_ = state;
    alreadyDone_ = false;
    if (current_ >= 0) emit({UiCommand::Kind::ClearHighlight, tutorial_.steps[static_cast<size_t>(current_)].id, "", "", 0, 0});
    emit({state == SessionState::Completed ? UiCommand::Kind::TutorialCompleted : UiCommand::Kind::TutorialFailed, "", text, "", 0, 0});
}

void Runtime::requiredCapabilities(const Condition& c, std::set<std::string>& out) const {
    switch (c.kind) {
        case ConditionKind::SelectionMatches: out.insert("selection.read"); out.insert("objects.inspect"); break;
        case ConditionKind::ObjectExists:
        case ConditionKind::ComponentExists:
        case ConditionKind::PropertyEquals: out.insert("objects.inspect"); break;
        case ConditionKind::PropertyChanged: out.insert("objects.inspect"); out.insert("events.subscribe"); break;
        case ConditionKind::EventReceived: out.insert("events.subscribe"); break;
        case ConditionKind::Manual:
        case ConditionKind::ActionSucceeded:
        case ConditionKind::Host: break;
        case ConditionKind::All:
        case ConditionKind::Any:
        case ConditionKind::Not: break;
    }
    for (const auto& child : c.children) requiredCapabilities(child, out);
}

void Runtime::enter(int index, bool fresh) {
    if (index < 0 || static_cast<size_t>(index) >= tutorial_.steps.size()) {
        finish(SessionState::Completed, tutorial_.title);
        return;
    }
    if (++transitions_ > policy_.maxTransitions) {
        diagnostics_.error("runtime.transition_limit", tutorial_.steps[static_cast<size_t>(index)].id, "too many step transitions, the tutorial looks like an endless loop");
        finish(SessionState::Failed, tutorial_.messages.endlessLoop);
        return;
    }
    if (!tutorial_.steps[static_cast<size_t>(index)].isFor(profile_.level)) {
        states_[static_cast<size_t>(index)] = StepState::Skipped; // not meant for this learner level
        enter(index + 1);
        return;
    }
    current_ = index;
    states_[static_cast<size_t>(index)] = StepState::WaitingForDetection;
    history_ = {};
    pending_ = -1;
    alreadyDone_ = false;
    const Step& step = tutorial_.steps[static_cast<size_t>(index)];

    // Capability negotiation: a step that cannot be detected here falls back to manual confirmation.
    std::set<std::string> needed(step.requires_.begin(), step.requires_.end());
    if (step.goal) requiredCapabilities(*step.goal, needed);
    manualFallback_ = false;
    for (const auto& cap : needed) {
        if (support(cap) == Support::Unsupported) {
            manualFallback_ = true;
            warnOnce("runtime.capability_missing", step.id, "adapter '" + adapter_.name() + "' does not support '" + cap + "'; the step needs manual confirmation");
        }
    }

    emit({UiCommand::Kind::StepShown, step.id, step.title, "", index + 1, static_cast<int>(tutorial_.steps.size())});
    if (!step.highlight.empty() && support("ui.highlight") != Support::Unsupported) {
        emit({UiCommand::Kind::Highlight, step.id, "", step.highlight, 0, 0});
    }
    if (!step.hint.empty() && profile_.showHints) emit({UiCommand::Kind::Hint, step.id, step.hint, "", 0, 0});
    if (manualFallback_) emit({UiCommand::Kind::Notice, step.id, tutorial_.messages.manualFallback, "", 0, 0});

    // A goal that already holds before the learner did anything here (the project, or an earlier tutorial, did it) does not
    // complete the step unseen: the step waits for step.confirm. The event history is still empty at this point, so only
    // state counts; events that arrive after the step was shown still complete it as usual.
    if (fresh && tutorial_.onAlreadyDone == OnAlreadyDone::Confirm && !manualFallback_ && step.goal && evaluate(*step.goal)) {
        alreadyDone_ = true;
        emit({UiCommand::Kind::Notice, step.id, tutorial_.messages.alreadyDone, "", 0, 0});
    }
}

// ---- Detection -----------------------------------------------------------------------------------

bool Runtime::evaluate(const Condition& c) {
    switch (c.kind) {
        case ConditionKind::Manual: return history_.confirmed;
        case ConditionKind::SelectionMatches: {
            const Resolution r = adapter_.resolveObject(c.object);
            if (r.status == ResolutionStatus::Ambiguous) warnOnce("runtime.ambiguous_object", c.object.name, "more than one object matches '" + c.object.name + "'; add an objectType to the tutorial");
            return r.status == ResolutionStatus::Found && !r.handle.empty() && adapter_.selection() == r.handle;
        }
        case ConditionKind::ObjectExists: {
            const Resolution r = adapter_.resolveObject(c.object);
            if (r.status == ResolutionStatus::Ambiguous) warnOnce("runtime.ambiguous_object", c.object.name, "more than one object matches '" + c.object.name + "'; add an objectType to the tutorial");
            return r.status == ResolutionStatus::Found;
        }
        case ConditionKind::ComponentExists: {
            const Resolution r = adapter_.resolveObject(c.object);
            return r.status == ResolutionStatus::Found && adapter_.hasComponent(r.handle, c.component);
        }
        case ConditionKind::PropertyEquals: {
            const Resolution r = adapter_.resolveObject(c.object);
            if (r.status != ResolutionStatus::Found) return false;
            auto value = adapter_.getProperty(r.handle, c.component, c.property);
            return value && *value == c.value;
        }
        case ConditionKind::PropertyChanged: {
            const Resolution r = adapter_.resolveObject(c.object);
            if (r.status != ResolutionStatus::Found) return false;
            for (const Event& e : history_.events) {
                if (e.type != "editor.property.changed") continue;
                if (e.payload.getString("object") != c.object.name || e.payload.getString("property") != c.property) continue;
                const std::string component = e.payload.getString("component");
                if (!c.component.empty() && !component.empty() && component != c.component) continue;
                return true;
            }
            return false;
        }
        case ConditionKind::EventReceived:
            for (const Event& e : history_.events) if (e.type == c.event) return true;
            return false;
        case ConditionKind::ActionSucceeded: return history_.actions.count(c.action) > 0;
        case ConditionKind::Host: return adapter_.hostCheck(c.check);
        case ConditionKind::All:
            for (const auto& child : c.children) if (!evaluate(child)) return false;
            return true;
        case ConditionKind::Any:
            for (const auto& child : c.children) if (evaluate(child)) return true;
            return false;
        case ConditionKind::Not: return !c.children.empty() && !evaluate(c.children.front());
    }
    return false;
}

bool Runtime::goalSatisfied() {
    const Step& step = tutorial_.steps[static_cast<size_t>(current_)];
    if (!step.goal || manualFallback_ || alreadyDone_) return history_.confirmed;
    return evaluate(*step.goal);
}

void Runtime::advanceFrom(int index) {
    const Step& step = tutorial_.steps[static_cast<size_t>(index)];
    for (const Branch& branch : step.next) {
        if (branch.when && !evaluate(*branch.when)) continue;
        if (branch.target == "$end") { finish(SessionState::Completed, tutorial_.title); return; }
        enter(tutorial_.indexOf(branch.target));
        return;
    }
    enter(index + 1);
}

void Runtime::settle() {
    while (session_ == SessionState::Running && current_ >= 0 &&
           states_[static_cast<size_t>(current_)] == StepState::WaitingForDetection && goalSatisfied()) {
        const int done = current_;
        states_[static_cast<size_t>(done)] = StepState::Completed;
        emit({UiCommand::Kind::StepCompleted, tutorial_.steps[static_cast<size_t>(done)].id, tutorial_.steps[static_cast<size_t>(done)].title, "", 0, 0});
        emit({UiCommand::Kind::ClearHighlight, tutorial_.steps[static_cast<size_t>(done)].id, "", "", 0, 0});
        advanceFrom(done);
    }
}

std::vector<UiCommand> Runtime::tick() {
    if (session_ == SessionState::Running) {
        // Events are handled one at a time so an event meant for the next step is never swallowed by the previous one.
        while (!queue_.empty() && session_ == SessionState::Running) {
            Event event = std::move(queue_.front());
            queue_.pop_front();
            if (event.type == "step.confirm") history_.confirmed = true;
            history_.events.push_back(std::move(event));
            settle();
        }
        settle(); // state may have changed without an event
    }
    std::vector<UiCommand> out;
    out.swap(outbox_);
    return out;
}

// ---- Show me / Do it for me ----------------------------------------------------------------------

ActionOutcome Runtime::runActions(const std::vector<ActionSpec>& actions, size_t from, bool firstConfirmed) {
    for (size_t i = from; i < actions.size(); ++i) {
        const ActionInfo* info = findAction(actions[i].id);
        if (!info) { diagnostics_.error("runtime.unknown_action", actions[i].id, "unknown action"); return ActionOutcome::Failed; }
        const bool confirmed = firstConfirmed && i == from;
        const bool needsConfirmation = info->risk >= 4 || info->risk > policy_.autoMaxRisk;
        if (needsConfirmation && !confirmed) {
            pending_ = static_cast<int>(i);
            emit({UiCommand::Kind::ConfirmationNeeded, currentStepId(), actions[i].id, "", 0, 0});
            return ActionOutcome::NeedsConfirmation;
        }
        const ActionResult result = adapter_.execute(actions[i]);
        if (!result.ok) {
            diagnostics_.error("runtime.action_failed", actions[i].id, result.error.empty() ? "the action failed" : result.error);
            emit({UiCommand::Kind::Notice, currentStepId(), tutorial_.messages.actionFailed + " " + result.error, "", 0, 0});
            return ActionOutcome::Failed;
        }
        history_.actions.insert(actions[i].id);
    }
    return ActionOutcome::Executed;
}

ActionOutcome Runtime::showMe() {
    if (session_ != SessionState::Running || current_ < 0) return ActionOutcome::Denied;
    const Step& step = tutorial_.steps[static_cast<size_t>(current_)];
    if (step.show.empty()) {
        if (!step.highlight.empty() && support("ui.highlight") != Support::Unsupported) {
            emit({UiCommand::Kind::Highlight, step.id, "", step.highlight, 0, 0});
            return ActionOutcome::Executed;
        }
        return ActionOutcome::Unsupported;
    }
    if (support("actions.execute") == Support::Unsupported) return ActionOutcome::Unsupported;
    return runActions(step.show, 0, false);
}

ActionOutcome Runtime::doItForMe() {
    if (session_ != SessionState::Running || current_ < 0) return ActionOutcome::Denied;
    const Step& step = tutorial_.steps[static_cast<size_t>(current_)];
    if (alreadyDone_ && step.goal) {
        // Nothing is left to do, so this completes the step like Confirm step. If the work was undone meanwhile, the step
        // goes back to normal detection and the actions run.
        if (evaluate(*step.goal)) {
            history_.confirmed = true;
            return ActionOutcome::Executed;
        }
        alreadyDone_ = false;
    }
    if (step.doIt.empty() || support("actions.execute") == Support::Unsupported) {
        emit({UiCommand::Kind::Notice, step.id, tutorial_.messages.manualOnly, "", 0, 0});
        return ActionOutcome::Unsupported;
    }
    return runActions(step.doIt, 0, false);
}

ActionOutcome Runtime::confirmAction(bool accept) {
    if (pending_ < 0 || session_ != SessionState::Running) return ActionOutcome::Denied;
    const size_t from = static_cast<size_t>(pending_);
    pending_ = -1;
    if (!accept) {
        emit({UiCommand::Kind::Notice, currentStepId(), tutorial_.messages.actionCancelled, "", 0, 0});
        return ActionOutcome::Denied;
    }
    const Step& step = tutorial_.steps[static_cast<size_t>(current_)];
    return runActions(step.doIt, from, true);
}

void Runtime::skip() {
    if (session_ != SessionState::Running || current_ < 0) return;
    const int index = current_;
    states_[static_cast<size_t>(index)] = StepState::Skipped;
    emit({UiCommand::Kind::ClearHighlight, tutorial_.steps[static_cast<size_t>(index)].id, "", "", 0, 0});
    enter(index + 1);
}

// ---- Persistence ---------------------------------------------------------------------------------

json::Value Runtime::save() const {
    json::Value v = json::Value::object();
    v.set("format", "tutorlume.tutorial.state");
    v.set("version", 1);
    v.set("tutorialId", tutorial_.id);
    v.set("tutorialVersion", tutorial_.version);
    v.set("session", toString(session_));
    v.set("currentStep", currentStepId());
    v.set("alreadyDone", alreadyDone_);
    json::Value steps = json::Value::object();
    for (size_t i = 0; i < tutorial_.steps.size(); ++i) steps.set(tutorial_.steps[i].id, toString(states_[i]));
    v.set("steps", steps);
    return v;
}

bool Runtime::restore(const json::Value& state) {
    if (state.getString("format") != "tutorlume.tutorial.state" || state.getString("tutorialId") != tutorial_.id) {
        diagnostics_.error("persistence.mismatch", "", "the saved state belongs to a different tutorial");
        return false;
    }
    const json::Value* steps = state.find("steps");
    if (!steps || !steps->isObject()) {
        diagnostics_.error("persistence.corrupt", "/steps", "the saved state has no step table");
        return false;
    }
    std::vector<StepState> loaded(tutorial_.steps.size(), StepState::Pending);
    for (size_t i = 0; i < tutorial_.steps.size(); ++i) {
        const std::string value = steps->getString(tutorial_.steps[i].id, "pending");
        if (value == "completed") loaded[i] = StepState::Completed;
        else if (value == "skipped") loaded[i] = StepState::Skipped;
        else if (value == "waiting_for_detection") loaded[i] = StepState::WaitingForDetection;
    }
    const std::string session = state.getString("session");
    const int current = tutorial_.indexOf(state.getString("currentStep"));
    queue_.clear();
    outbox_.clear();
    pending_ = -1;
    alreadyDone_ = false;
    states_ = loaded;
    if (session == "completed") {
        session_ = SessionState::Completed;
        current_ = -1;
        return true;
    }
    if (session != "running" || current < 0) {
        // The tutorial changed since it was saved: resume at the first step that is not done.
        diagnostics_.warning("persistence.step_missing", "/currentStep", "the saved step no longer exists, resuming at the first unfinished step");
        int first = 0;
        while (static_cast<size_t>(first) < loaded.size() && (loaded[static_cast<size_t>(first)] == StepState::Completed || loaded[static_cast<size_t>(first)] == StepState::Skipped)) ++first;
        session_ = SessionState::Running;
        enter(first);
        return true;
    }
    session_ = SessionState::Running;
    // Re-enter: the goal is re-checked against the real editor state, never trusted from disk. The learner already saw this
    // step, so a goal that holds now completes it; a step that was waiting as already done keeps waiting for step.confirm.
    enter(current, false);
    const json::Value* alreadyDone = state.find("alreadyDone");
    if (alreadyDone && alreadyDone->asBool() && session_ == SessionState::Running && current_ == current && !manualFallback_ &&
        tutorial_.onAlreadyDone == OnAlreadyDone::Confirm && tutorial_.steps[static_cast<size_t>(current)].goal) {
        alreadyDone_ = true;
        emit({UiCommand::Kind::Notice, tutorial_.steps[static_cast<size_t>(current)].id, tutorial_.messages.alreadyDone, "", 0, 0});
    }
    return true;
}

json::Value Runtime::snapshot() const {
    json::Value v = json::Value::object();
    v.set("session", toString(session_));
    v.set("step", currentStepId());
    v.set("stepState", toString(currentStepState()));
    v.set("manualFallback", manualFallback_);
    v.set("alreadyDone", alreadyDone_);
    v.set("awaitingConfirmation", awaitingConfirmation());
    json::Value steps = json::Value::object();
    for (size_t i = 0; i < tutorial_.steps.size(); ++i) steps.set(tutorial_.steps[i].id, toString(states_[i]));
    v.set("steps", steps);
    return v;
}

bool Runtime::localize(const json::Value& strings) {
    return applyStrings(tutorial_, strings, diagnostics_);
}

} // namespace tutorlume::tutorial
