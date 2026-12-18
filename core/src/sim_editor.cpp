#include "tutorlume/tutorial/sim_editor.hpp"

namespace tutorlume::tutorial {

SimEditor::SimEditor() {
    for (const char* id : {"selection.read", "objects.inspect", "ui.highlight", "actions.execute", "events.subscribe"}) caps_[id] = Support::Native;
    caps_["actions.undo"] = Support::Unsupported;
    caps_["ui.blocking"] = Support::Unsupported;
    caps_["timeline.inspect"] = Support::Unsupported;
}

ObjectRef SimEditor::refOf(const json::Value& v) {
    return {v.getString("name"), v.getString("objectType")};
}

SimEditor::Object* SimEditor::byHandle(const std::string& handle) {
    for (auto& o : objects_) if (o.handle == handle) return &o;
    return nullptr;
}

SimEditor SimEditor::fromJson(const json::Value& state) {
    SimEditor sim;
    if (const json::Value* caps = state.find("capabilities")) {
        for (const auto& m : caps->members()) if (auto s = parseSupport(m.second.asString())) sim.caps_[m.first] = *s;
    }
    if (const json::Value* objs = state.find("objects")) {
        for (const auto& item : objs->items()) {
            sim.create(item.getString("name"), item.getString("type", "GameObject"));
            Object& o = sim.objects_.back();
            if (const json::Value* comps = item.find("components")) {
                for (const auto& c : comps->items()) o.components.push_back(c.asString());
            }
            if (const json::Value* props = item.find("properties")) {
                for (const auto& m : props->members()) o.properties[m.first] = m.second;
            }
        }
    }
    sim.events_.clear();
    const std::string selection = state.getString("selection");
    if (!selection.empty()) {
        sim.select(selection);
        sim.events_.clear();
    }
    return sim;
}

Resolution SimEditor::resolveObject(const ObjectRef& ref) {
    Resolution r;
    int matches = 0;
    for (const auto& o : objects_) {
        if (o.name != ref.name) continue;
        if (!ref.objectType.empty() && o.type != ref.objectType) continue;
        ++matches;
        r.handle = o.handle;
    }
    if (matches == 0) { r.status = ResolutionStatus::NotFound; r.handle.clear(); r.diagnostic = "no object named '" + ref.name + "'"; }
    else if (matches == 1) { r.status = ResolutionStatus::Found; r.confidence = 1.f; }
    else { r.status = ResolutionStatus::Ambiguous; r.handle.clear(); r.confidence = 0.f; r.diagnostic = "several objects named '" + ref.name + "'"; }
    return r;
}

bool SimEditor::hasComponent(const std::string& handle, const std::string& component) {
    const Object* o = byHandle(handle);
    if (!o) return false;
    for (const auto& c : o->components) if (c == component) return true;
    return false;
}

std::optional<json::Value> SimEditor::getProperty(const std::string& handle, const std::string& component, const std::string& property) {
    const Object* o = byHandle(handle);
    if (!o) return std::nullopt;
    if (!component.empty()) {
        auto it = o->properties.find(component + "." + property);
        if (it == o->properties.end()) return std::nullopt;
        return it->second;
    }
    for (const auto& kv : o->properties) {
        const std::string& key = kv.first;
        if (key == property || (key.size() > property.size() && key.compare(key.size() - property.size() - 1, std::string::npos, "." + property) == 0)) return kv.second;
    }
    return std::nullopt;
}

bool SimEditor::select(const std::string& name) {
    const Resolution r = resolveObject({name, ""});
    if (r.status != ResolutionStatus::Found) return false;
    selected_ = r.handle;
    json::Value p = json::Value::object();
    p.set("object", name);
    events_.push_back({"editor.selection.changed", p});
    return true;
}

bool SimEditor::create(const std::string& name, const std::string& type) {
    Object o;
    o.handle = "obj-" + std::to_string(nextId_++);
    o.name = name;
    o.type = type.empty() ? "GameObject" : type;
    o.components.push_back("Transform");
    objects_.push_back(std::move(o));
    json::Value p = json::Value::object();
    p.set("object", name);
    events_.push_back({"editor.object.created", p});
    return true;
}

bool SimEditor::addComponent(const std::string& name, const std::string& component) {
    const Resolution r = resolveObject({name, ""});
    if (r.status != ResolutionStatus::Found) return false;
    byHandle(r.handle)->components.push_back(component);
    json::Value p = json::Value::object();
    p.set("object", name);
    p.set("component", component);
    events_.push_back({"editor.component.added", p});
    return true;
}

bool SimEditor::setProperty(const std::string& name, const std::string& component, const std::string& property, json::Value value) {
    const Resolution r = resolveObject({name, ""});
    if (r.status != ResolutionStatus::Found) return false;
    byHandle(r.handle)->properties[component.empty() ? property : component + "." + property] = std::move(value);
    json::Value p = json::Value::object();
    p.set("object", name);
    p.set("component", component);
    p.set("property", property);
    events_.push_back({"editor.property.changed", p});
    return true;
}

std::vector<Event> SimEditor::takeEvents() {
    std::vector<Event> out;
    out.swap(events_);
    return out;
}

ActionResult SimEditor::execute(const ActionSpec& a) {
    executed_.push_back(a.id);
    const json::Value& args = a.args;
    auto fail = [](std::string why) { return ActionResult{false, std::move(why)}; };
    auto objectArg = [&](const char* key, ObjectRef& out) {
        const json::Value* v = args.find(key);
        if (!v || !v->isObject()) return false;
        out = refOf(*v);
        return true;
    };
    ObjectRef ref;
    if (a.id == "editor.open_panel") { panels_.push_back(args.getString("panel")); return {true, ""}; }
    if (a.id == "editor.focus_element") { focused_.push_back(args.getString("element")); return {true, ""}; }
    if (a.id == "editor.create_folder") { folders_.push_back(args.getString("path")); return {true, ""}; }
    if (a.id == "editor.import_asset") { return {true, ""}; }
    if (a.id == "editor.create_object") { create(args.getString("name"), args.getString("objectType")); return {true, ""}; }
    if (!objectArg("object", ref)) return fail("missing object argument");
    const Resolution r = resolveObject(ref);
    if (r.status == ResolutionStatus::Ambiguous) return fail("the object reference is ambiguous: " + ref.name);
    if (r.status != ResolutionStatus::Found) return fail("object not found: " + ref.name);
    if (a.id == "editor.select_object") return select(ref.name) ? ActionResult{true, ""} : fail("could not select");
    if (a.id == "editor.add_component") return addComponent(ref.name, args.getString("component")) ? ActionResult{true, ""} : fail("could not add component");
    if (a.id == "editor.set_property") {
        const json::Value* value = args.find("value");
        setProperty(ref.name, args.getString("component"), args.getString("property"), value ? *value : json::Value());
        return {true, ""};
    }
    return fail("unsupported action " + a.id);
}

} // namespace tutorlume::tutorial
