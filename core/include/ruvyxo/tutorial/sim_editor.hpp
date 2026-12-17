// Ruvyxo Tutorial Engine - simulated editor used by the tests and the conformance vectors.
#pragma once

#include "runtime.hpp"

namespace ruvyxo::tutorial {

class SimEditor : public EditorAdapter {
public:
    struct Object {
        std::string handle;
        std::string name;
        std::string type;
        std::vector<std::string> components;
        std::map<std::string, json::Value> properties; // key: "Component.property"
    };

    SimEditor();
    // {"capabilities": {...}, "objects": [{"name","type","components","properties"}], "selection": "Name"}
    static SimEditor fromJson(const json::Value& state);

    // Mutations that behave like a user working in the editor. Each one queues the matching editor event.
    bool select(const std::string& name);
    bool create(const std::string& name, const std::string& type);
    bool addComponent(const std::string& name, const std::string& component);
    bool setProperty(const std::string& name, const std::string& component, const std::string& property, json::Value value);
    std::vector<Event> takeEvents();

    void setCapability(const std::string& id, Support support) { caps_[id] = support; }
    const std::vector<std::string>& panels() const { return panels_; }
    const std::vector<std::string>& focused() const { return focused_; }
    const std::vector<std::string>& folders() const { return folders_; }
    const std::vector<Object>& objects() const { return objects_; }
    const std::vector<std::string>& executed() const { return executed_; }

    // EditorAdapter
    std::string name() const override { return "simulator"; }
    std::map<std::string, Support> capabilities() const override { return caps_; }
    Resolution resolveObject(const ObjectRef& ref) override;
    std::string selection() override { return selected_; }
    bool hasComponent(const std::string& handle, const std::string& component) override;
    std::optional<json::Value> getProperty(const std::string& handle, const std::string& component, const std::string& property) override;
    ActionResult execute(const ActionSpec& action) override;

private:
    Object* byHandle(const std::string& handle);
    static ObjectRef refOf(const json::Value& v);

    std::vector<Object> objects_;
    std::map<std::string, Support> caps_;
    std::string selected_;
    std::vector<Event> events_;
    std::vector<std::string> panels_, focused_, folders_, executed_;
    int nextId_ = 1;
};

} // namespace ruvyxo::tutorial
