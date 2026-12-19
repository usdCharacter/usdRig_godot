#include "rigexec_brain.h"

#include "rigexec_player.h"

#include "brainBinary/program.h"
#include "brainRig/rigBinding.h"
#include "brainRuntime/runtime.h"
#include "rigExecRuntime/runtime.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/navigation_server3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <limits>

namespace rigexec {

namespace {

godot::Variant ToVariant(const brain::Value &v) {
    switch (v.type) {
    case brain::ValueType::Bool:
    case brain::ValueType::Event: return v.i != 0;
    case brain::ValueType::Int: return int64_t(v.i);
    case brain::ValueType::Float: return double(v.f[0]);
    case brain::ValueType::Float2: return godot::Vector2(v.f[0], v.f[1]);
    case brain::ValueType::Float3: return godot::Vector3(v.f[0], v.f[1], v.f[2]);
    case brain::ValueType::Quatf: return godot::Quaternion(v.f[0], v.f[1], v.f[2], v.f[3]);
    }
    return godot::Variant();
}

// A Variant as a value of \p type; false when it does not convert.
bool FromVariant(const godot::Variant &in, brain::ValueType type, brain::Value *out) {
    const godot::Variant::Type vt = in.get_type();
    const bool number = vt == godot::Variant::FLOAT || vt == godot::Variant::INT ||
                        vt == godot::Variant::BOOL;
    switch (type) {
    case brain::ValueType::Bool:
        if (!number) return false;
        *out = brain::Value::Bool(bool(in));
        return true;
    case brain::ValueType::Event:
        if (!number) return false;
        *out = brain::Value::Event(bool(in));
        return true;
    case brain::ValueType::Int:
        if (!number) return false;
        *out = brain::Value::Int(int32_t(int64_t(in)));
        return true;
    case brain::ValueType::Float:
        if (!number) return false;
        *out = brain::Value::Float(float(double(in)));
        return true;
    case brain::ValueType::Float2:
        if (vt == godot::Variant::VECTOR2) {
            const godot::Vector2 v = in;
            *out = brain::Value::Float2(v.x, v.y);
            return true;
        }
        return false;
    case brain::ValueType::Float3:
        if (vt == godot::Variant::VECTOR3) {
            const godot::Vector3 v = in;
            *out = brain::Value::Float3(v.x, v.y, v.z);
            return true;
        }
        return false;
    case brain::ValueType::Quatf:
        if (vt == godot::Variant::QUATERNION) {
            const godot::Quaternion q = in;
            *out = brain::Value::Quatf(q.x, q.y, q.z, q.w);
            return true;
        }
        return false;
    }
    return false;
}

bool LabelMatches(const std::string &label, const godot::String &name) {
    return BrainLabelName(label) == name || godot::String::utf8(label.c_str()) == name;
}

} // namespace

// The brain::Host behind RigHost for everything that is not a rig write:
// capsule moves, sensors and events go back to the node.
class BrainEngineHost : public brain::Host {
public:
    explicit BrainEngineHost(RigExecBrain *node) : _node(node) {}

    bool SetRigInput(uint32_t, uint8_t, const void *) override { return false; }
    bool ResetRigInput(uint32_t) override { return false; }
    void CommitRigInputs() override {}
    bool QuerySensor(uint32_t sensor, brain::Value *result, float *confidence) override {
        return _node->_on_sensor(sensor, result, confidence);
    }
    void EmitEvent(uint32_t output, brain::EventPhase phase, const brain::Value *payload,
                   size_t count) override {
        _node->_on_event(output, int(phase), payload, count);
    }
    void MoveCapsule(const float velocity[3], float dt) override {
        _node->_on_capsule(brain::kNone, velocity, dt);
    }
    void MoveCapsuleOutput(uint32_t output, const float velocity[3], float dt) override {
        _node->_on_capsule(output, velocity, dt);
    }

private:
    RigExecBrain *_node;
};

RigExecBrain::RigExecBrain() = default;
RigExecBrain::~RigExecBrain() { stop(); }

void RigExecBrain::_bind_methods() {
    using godot::ClassDB;
    using godot::D_METHOD;
    ClassDB::bind_method(D_METHOD("set_program", "program"), &RigExecBrain::set_program);
    ClassDB::bind_method(D_METHOD("get_program"), &RigExecBrain::get_program);
    ClassDB::bind_method(D_METHOD("set_player_path", "path"), &RigExecBrain::set_player_path);
    ClassDB::bind_method(D_METHOD("get_player_path"), &RigExecBrain::get_player_path);
    ClassDB::bind_method(D_METHOD("set_body_path", "path"), &RigExecBrain::set_body_path);
    ClassDB::bind_method(D_METHOD("get_body_path"), &RigExecBrain::get_body_path);
    ClassDB::bind_method(D_METHOD("set_autostart", "on"), &RigExecBrain::set_autostart);
    ClassDB::bind_method(D_METHOD("get_autostart"), &RigExecBrain::get_autostart);
    ClassDB::bind_method(D_METHOD("set_autotick", "on"), &RigExecBrain::set_autotick);
    ClassDB::bind_method(D_METHOD("get_autotick"), &RigExecBrain::get_autotick);
    ClassDB::bind_method(D_METHOD("set_seed", "seed"), &RigExecBrain::set_seed);
    ClassDB::bind_method(D_METHOD("get_seed"), &RigExecBrain::get_seed);
    ClassDB::bind_method(D_METHOD("set_world_scale", "scale"), &RigExecBrain::set_world_scale);
    ClassDB::bind_method(D_METHOD("get_world_scale"), &RigExecBrain::get_world_scale);
    ClassDB::bind_method(D_METHOD("set_gravity", "gravity"), &RigExecBrain::set_gravity);
    ClassDB::bind_method(D_METHOD("get_gravity"), &RigExecBrain::get_gravity);
    ClassDB::bind_method(D_METHOD("set_max_ticks_per_frame", "ticks"),
                         &RigExecBrain::set_max_ticks_per_frame);
    ClassDB::bind_method(D_METHOD("get_max_ticks_per_frame"),
                         &RigExecBrain::get_max_ticks_per_frame);
    ClassDB::bind_method(D_METHOD("set_sensor_handler", "handler"),
                         &RigExecBrain::set_sensor_handler);
    ClassDB::bind_method(D_METHOD("get_sensor_handler"), &RigExecBrain::get_sensor_handler);
    ClassDB::bind_method(D_METHOD("start"), &RigExecBrain::start);
    ClassDB::bind_method(D_METHOD("stop"), &RigExecBrain::stop);
    ClassDB::bind_method(D_METHOD("is_running"), &RigExecBrain::is_running);
    ClassDB::bind_method(D_METHOD("advance", "delta"), &RigExecBrain::advance);
    ClassDB::bind_method(D_METHOD("tick"), &RigExecBrain::tick);
    ClassDB::bind_method(D_METHOD("push_input", "channel", "value", "source"),
                         &RigExecBrain::push_input, DEFVAL(godot::String()));
    ClassDB::bind_method(D_METHOD("set_source_enabled", "source", "enabled"),
                         &RigExecBrain::set_source_enabled);
    ClassDB::bind_method(D_METHOD("get_out_channel", "channel"), &RigExecBrain::get_out_channel);
    ClassDB::bind_method(D_METHOD("get_slot", "name"), &RigExecBrain::get_slot);
    ClassDB::bind_method(D_METHOD("get_active_state", "machine"),
                         &RigExecBrain::get_active_state, DEFVAL(godot::String()));
    ClassDB::bind_method(D_METHOD("get_active_states"), &RigExecBrain::get_active_states);
    ClassDB::bind_method(D_METHOD("get_tick"), &RigExecBrain::get_tick);
    ClassDB::bind_method(D_METHOD("get_dt"), &RigExecBrain::get_dt);
    ClassDB::bind_method(D_METHOD("get_capsule_velocity"), &RigExecBrain::get_capsule_velocity);
    ClassDB::bind_method(D_METHOD("get_last_error"), &RigExecBrain::get_last_error);

    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::OBJECT, "program",
                                     godot::PROPERTY_HINT_RESOURCE_TYPE, "BrainExecProgram"),
                 "set_program", "get_program");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::NODE_PATH, "player_path",
                                     godot::PROPERTY_HINT_NODE_PATH_VALID_TYPES, "RigExecPlayer"),
                 "set_player_path", "get_player_path");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::NODE_PATH, "body_path",
                                     godot::PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"),
                 "set_body_path", "get_body_path");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::BOOL, "autostart"), "set_autostart",
                 "get_autostart");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::BOOL, "autotick"), "set_autotick",
                 "get_autotick");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "seed"), "set_seed", "get_seed");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "world_scale"), "set_world_scale",
                 "get_world_scale");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::FLOAT, "gravity"), "set_gravity",
                 "get_gravity");
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "max_ticks_per_frame",
                                     godot::PROPERTY_HINT_RANGE, "1,64"),
                 "set_max_ticks_per_frame", "get_max_ticks_per_frame");

    ADD_SIGNAL(godot::MethodInfo("brain_event", godot::PropertyInfo(godot::Variant::STRING, "name"),
                                 godot::PropertyInfo(godot::Variant::INT, "phase"),
                                 godot::PropertyInfo(godot::Variant::ARRAY, "payload")));
    ADD_SIGNAL(godot::MethodInfo("state_changed",
                                 godot::PropertyInfo(godot::Variant::STRING, "machine"),
                                 godot::PropertyInfo(godot::Variant::STRING, "state")));
}

void RigExecBrain::_notification(int what) {
    if (godot::Engine::get_singleton()->is_editor_hint()) return;
    switch (what) {
    case NOTIFICATION_READY:
        set_physics_process(true);
        if (_autostart && _program.is_valid() && !start()) {
            godot::UtilityFunctions::push_error("RigExecBrain: " + _last_error);
        }
        break;
    case NOTIFICATION_PHYSICS_PROCESS:
        if (_autotick && _brain) advance(get_physics_process_delta_time());
        break;
    case NOTIFICATION_EXIT_TREE:
        stop();
        break;
    default:
        break;
    }
}

void RigExecBrain::set_program(const godot::Ref<BrainExecProgram> &program) {
    stop();
    _program = program;
}

godot::Ref<BrainExecProgram> RigExecBrain::get_program() const { return _program; }
void RigExecBrain::set_player_path(const godot::NodePath &path) { _player_path = path; }
godot::NodePath RigExecBrain::get_player_path() const { return _player_path; }
void RigExecBrain::set_body_path(const godot::NodePath &path) { _body_path = path; }
godot::NodePath RigExecBrain::get_body_path() const { return _body_path; }

RigExecPlayer *RigExecBrain::_find_player() const {
    if (_player_path.is_empty()) return nullptr;
    return godot::Object::cast_to<RigExecPlayer>(get_node_or_null(_player_path));
}

godot::Node3D *RigExecBrain::_find_body() const {
    if (_body_path.is_empty()) return nullptr;
    return godot::Object::cast_to<godot::Node3D>(get_node_or_null(_body_path));
}

bool RigExecBrain::is_running() const { return bool(_brain); }

void RigExecBrain::stop() {
    _taps.reset();
    _brain.reset();
    _rig_host.reset();
    _engine_host.reset();
    _player = nullptr;
    _accumulator = 0.0;
    _events.clear();
    _state_changes.clear();
    _last_states.clear();
}

bool RigExecBrain::start() {
    stop();
    if (_program.is_null() || !_program->is_valid()) {
        _last_error = _program.is_null() ? godot::String("no program")
                                         : "the program was refused: " + _program->get_error();
        return false;
    }
    const std::shared_ptr<const brain::Program> program = _program->program();
    RigExecPlayer *player = _find_player();
    rigExec::RigExecRuntimeReader *reader = player ? player->runtime_reader() : nullptr;
    if (program->rig.tableHash != 0) {
        if (!player) {
            _last_error = "the program drives a rig, and player_path names no RigExecPlayer";
            return false;
        }
        if (!reader) {
            _last_error = "the player's rig does not open: " + player->get_last_error();
            return false;
        }
        std::string why;
        if (!brain::CheckRigPin(*program, *reader, &why)) {
            _last_error = godot::String::utf8(why.c_str());
            return false;
        }
    }
    _engine_host = std::make_unique<BrainEngineHost>(this);
    _rig_host = std::make_unique<brain::RigHost>(reader, _engine_host.get());
    std::string why;
    _brain = brain::Brain::Create(program, _rig_host.get(), uint64_t(_seed), &why);
    if (!_brain) {
        _last_error = "the brain was refused: " + godot::String::utf8(why.c_str());
        stop();
        return false;
    }
    if (!program->taps.empty() && reader) {
        _taps = brain::TapReader::Create(*program, *reader, &why);
        if (!_taps) {
            _last_error = "the program's taps do not bind: " + godot::String::utf8(why.c_str());
            stop();
            return false;
        }
    }
    _player = player;
    _last_states.assign(program->machines.size(), brain::kNone);
    _last_error = "";
    return true;
}

int RigExecBrain::advance(double delta) {
    if (!_brain || delta <= 0.0) return 0;
    const double dt = _brain->GetDt();
    _accumulator += delta;
    int ran = 0;
    while (_accumulator + 1e-9 >= dt && ran < _max_ticks) {
        _accumulator -= dt;
        if (!tick()) break;
        ++ran;
    }
    // A frame that fell behind by more than max_ticks_per_frame drops the
    // rest rather than spiralling.
    if (_accumulator > dt) _accumulator = std::fmod(_accumulator, dt);
    if (ran > 0 && _player && !_taps) _player->evaluate();
    return ran;
}

bool RigExecBrain::tick() {
    if (!_brain) {
        _last_error = "the brain is not running";
        return false;
    }
    _capsule_active = false;
    _capsule[0] = _capsule[1] = _capsule[2] = 0;
    _brain->Tick();
    if (_rig_host->GetFailureCount() > 0) {
        godot::UtilityFunctions::push_warning(
            "RigExecBrain: rig write refused: " +
            godot::String::utf8(_rig_host->GetLastError().c_str()));
        _rig_host->ClearErrors();
    }
    _apply_capsule(_brain->GetDt());
    if (_taps && _player) {
        if (_player->evaluate()) _feed_taps();
    }
    // State changes, read after the tick.
    const brain::Program &program = _brain->GetProgram();
    for (size_t m = 0; m < program.machines.size(); ++m) {
        const uint32_t state = _brain->GetActiveState(uint32_t(m));
        if (state != _last_states[m]) {
            _last_states[m] = state;
            _state_changes.emplace_back(
                BrainLabelName(program.machines[m].label),
                state < program.states.size() ? BrainLabelName(program.states[state].label)
                                              : godot::String());
        }
    }
    _flush_signals();
    return true;
}

bool RigExecBrain::_feed_taps() {
    return _taps->Visit([this](uint32_t tap, const brain::Value &value) {
        _brain->FeedTap(tap, value);
    }) > 0;
}

void RigExecBrain::_flush_signals() {
    // Copies first: a handler may push input or stop the brain.
    std::vector<std::pair<godot::String, godot::String>> changes;
    changes.swap(_state_changes);
    std::vector<PendingEvent> events;
    events.swap(_events);
    for (const auto &change : changes)
        emit_signal("state_changed", change.first, change.second);
    for (const PendingEvent &event : events)
        emit_signal("brain_event", event.name, event.phase, event.payload);
}

void RigExecBrain::_on_capsule(uint32_t, const float velocity[3], float) {
    _capsule_active = true;
    for (int i = 0; i < 3; ++i) _capsule[i] += velocity[i];
}

void RigExecBrain::_apply_capsule(double dt) {
    godot::Node3D *body = _find_body();
    if (!body) return;
    const godot::Vector3 local(_capsule[0], _capsule[1], _capsule[2]);
    const godot::Vector3 world = body->get_global_basis().xform(local) * _world_scale;
    _capsule_velocity = world;
    if (godot::CharacterBody3D *character = godot::Object::cast_to<godot::CharacterBody3D>(body)) {
        godot::Vector3 v = character->get_velocity();
        v.x = world.x;
        v.z = world.z;
        if (_gravity > 0.0) {
            if (character->is_on_floor()) {
                if (v.y < 0) v.y = 0;
            } else {
                v.y -= float(_gravity * dt);
            }
        } else {
            v.y = world.y;
        }
        // move_and_slide moves by the physics step, which need not be the
        // brain's tick: physics may run at another rate, and Engine.time_scale
        // scales the step. Scale the velocity so the body moves velocity * dt
        // per brain tick, then give it back its real velocity, slid.
        const double step = character->get_physics_process_delta_time();
        const double k = step > 0.0 ? dt / step : 1.0;
        character->set_velocity(v * float(k));
        character->move_and_slide();
        if (k != 1.0) character->set_velocity(character->get_velocity() / float(k));
        return;
    }
    if (_capsule_active) body->set_global_position(body->get_global_position() + world * dt);
}

bool RigExecBrain::_on_sensor(uint32_t sensor, void *result_ptr, float *confidence) {
    brain::Value *result = static_cast<brain::Value *>(result_ptr);
    const brain::Program &program = _brain->GetProgram();
    if (sensor >= program.sensors.size()) return false;
    const brain::SensorDef &def = program.sensors[sensor];
    const brain::ValueType type = def.resultSlot < program.slots.size()
                                      ? program.slots[def.resultSlot].type
                                      : brain::ValueType::Bool;
    godot::Node3D *body = _find_body();
    const godot::Transform3D frame =
        body ? body->get_global_transform() : godot::Transform3D();
    const double scale = _world_scale > 0.0 ? _world_scale : 1.0;
    *confidence = 1.0f;

    static const char *kinds[] = {"sight", "hearing", "navQuery", "raycast", "proximity"};
    if (_sensor_handler.is_valid()) {
        godot::Dictionary query;
        godot::PackedStringArray tags;
        for (const std::string &tag : def.filterTags) tags.push_back(godot::String::utf8(tag.c_str()));
        query["sensor"] = BrainLabelName(def.label);
        query["kind"] = kinds[uint8_t(def.kind) < 5 ? uint8_t(def.kind) : 0];
        query["range"] = def.range * scale;
        query["fov"] = def.fov;
        query["tags"] = tags;
        query["origin"] = frame.origin;
        query["result_type"] = brain::ValueTypeName(type);
        const godot::Variant answer = _sensor_handler.call(query);
        if (answer.get_type() == godot::Variant::DICTIONARY) {
            const godot::Dictionary d = answer;
            if (d.has("confidence")) *confidence = float(double(d["confidence"]));
            if (d.has("value")) return FromVariant(d["value"], type, result);
        } else if (answer.get_type() != godot::Variant::NIL) {
            return FromVariant(answer, type, result);
        }
        // A null answer falls through to the built-in query.
    }

    // Built-in: the nearest Node3D of the groups the filter tags name.
    if (!body || def.filterTags.empty() || !is_inside_tree()) return false;
    const double range = double(def.range) * scale;
    const godot::Vector3 origin = frame.origin;
    const godot::Vector3 forward = -frame.basis.get_column(2).normalized();
    godot::Node3D *best = nullptr;
    double best_distance = std::numeric_limits<double>::infinity();
    int count = 0;
    for (const std::string &tag : def.filterTags) {
        const godot::TypedArray<godot::Node> nodes =
            get_tree()->get_nodes_in_group(godot::StringName(tag.c_str()));
        for (int64_t i = 0; i < nodes.size(); ++i) {
            godot::Node3D *node = godot::Object::cast_to<godot::Node3D>(nodes[i]);
            if (!node || node == body) continue;
            const godot::Vector3 to = node->get_global_position() - origin;
            const double distance = to.length();
            if (def.kind != brain::SensorKind::NavQuery && distance > range) continue;
            if (def.kind == brain::SensorKind::Sight && distance > 1e-6) {
                const double cosine = forward.dot(to / float(distance));
                if (cosine < std::cos(def.fov * 0.5 * 3.14159265358979323846 / 180.0)) continue;
            }
            ++count;
            if (distance < best_distance) {
                best_distance = distance;
                best = node;
            }
        }
    }
    godot::Vector3 target_offset;
    double reported = best_distance;
    if (best) {
        target_offset = best->get_global_position() - origin;
        if (def.kind == brain::SensorKind::NavQuery) {
            // The next corner of the navigation path, when the world has a
            // navigation map that answers; the straight line otherwise.
            // Corners nearer than 0.25 engine units are skipped.
            godot::NavigationServer3D *nav = godot::NavigationServer3D::get_singleton();
            const godot::RID map = body->get_world_3d()->get_navigation_map();
            if (nav && map.is_valid()) {
                const godot::PackedVector3Array path =
                    nav->map_get_path(map, origin, best->get_global_position(), true);
                if (path.size() >= 2) {
                    double length = 0;
                    for (int64_t i = 1; i < path.size(); ++i)
                        length += (path[i] - path[i - 1]).length();
                    reported = length;
                    for (int64_t i = 1; i < path.size(); ++i) {
                        const godot::Vector3 step = path[i] - origin;
                        if (godot::Vector3(step.x, 0, step.z).length() > 0.25 ||
                            i + 1 == path.size()) {
                            target_offset = step;
                            break;
                        }
                    }
                }
            }
        }
    }
    switch (type) {
    case brain::ValueType::Bool:
        *result = brain::Value::Bool(best != nullptr);
        return true;
    case brain::ValueType::Int:
        *result = brain::Value::Int(count);
        return true;
    case brain::ValueType::Float:
        *result = brain::Value::Float(best ? float(reported / scale) : def.range);
        return true;
    case brain::ValueType::Float3: {
        if (!best) return false;
        const godot::Vector3 local = frame.basis.xform_inv(target_offset) / float(scale);
        *result = brain::Value::Float3(local.x, local.y, local.z);
        return true;
    }
    default:
        return false;
    }
}

void RigExecBrain::_on_event(uint32_t output, int phase, const void *payload_ptr, size_t count) {
    const brain::Value *payload = static_cast<const brain::Value *>(payload_ptr);
    const brain::Program &program = _brain->GetProgram();
    PendingEvent event;
    event.name = output < program.outputs.size() ? BrainLabelName(program.outputs[output].label)
                                                 : godot::String::num_int64(output);
    event.phase = phase;
    for (size_t i = 0; i < count; ++i) event.payload.push_back(ToVariant(payload[i]));
    _events.push_back(event);
}

int RigExecBrain::_find_channel(const godot::String &name, bool in) const {
    const brain::Program &program = _brain->GetProgram();
    for (size_t c = 0; c < program.channels.size(); ++c) {
        const brain::ChannelDef &def = program.channels[c];
        if ((def.direction == brain::ChannelDirection::In) == in && LabelMatches(def.label, name))
            return int(c);
    }
    return -1;
}

int RigExecBrain::_find_source(const godot::String &name) const {
    const brain::Program &program = _brain->GetProgram();
    if (name.is_empty()) return program.sources.empty() ? -1 : 0;
    for (size_t s = 0; s < program.sources.size(); ++s) {
        if (LabelMatches(program.sources[s].label, name)) return int(s);
    }
    return -1;
}

bool RigExecBrain::push_input(const godot::String &channel, const godot::Variant &value,
                              const godot::String &source) {
    if (!_brain) {
        _last_error = "the brain is not running";
        return false;
    }
    const int c = _find_channel(channel, true);
    if (c < 0) {
        _last_error = "no input channel named " + channel;
        return false;
    }
    const int s = _find_source(source);
    if (s < 0) {
        _last_error = "no source named " + source;
        return false;
    }
    const brain::ChannelDef &def = _brain->GetProgram().channels[size_t(c)];
    brain::Value v;
    if (!FromVariant(value, def.type, &v)) {
        _last_error = godot::String("a ") + godot::Variant::get_type_name(value.get_type()) +
                      " does not convert to the " + brain::ValueTypeName(def.type) +
                      " channel " + channel;
        return false;
    }
    if (!_brain->PushInput(uint32_t(c), uint32_t(s), v)) {
        _last_error = "the brain refused the value for " + channel;
        return false;
    }
    return true;
}

bool RigExecBrain::set_source_enabled(const godot::String &source, bool enabled) {
    if (!_brain) return false;
    const int s = _find_source(source);
    return s >= 0 && _brain->SetSourceEnabled(uint32_t(s), enabled);
}

godot::Variant RigExecBrain::get_out_channel(const godot::String &channel) const {
    if (!_brain) return godot::Variant();
    const int c = _find_channel(channel, false);
    brain::Value v;
    if (c < 0 || !_brain->GetOutChannel(uint32_t(c), &v)) return godot::Variant();
    return ToVariant(v);
}

godot::Variant RigExecBrain::get_slot(const godot::String &name) const {
    if (!_brain) return godot::Variant();
    const brain::Program &program = _brain->GetProgram();
    // A slot's label is "<Blackboard>.slot:<name>"; the bare slot name
    // also finds it when only one blackboard has a slot of that name.
    int64_t bare = -1;
    int bareCount = 0;
    for (size_t s = 0; s < program.slots.size(); ++s) {
        const std::string &label = program.slots[s].label;
        if (LabelMatches(label, name)) return ToVariant(_brain->GetSlot(uint32_t(s)));
        const size_t at = label.rfind(".slot:");
        if (at != std::string::npos &&
            godot::String::utf8(label.c_str() + at + 6) == name) {
            bare = int64_t(s);
            ++bareCount;
        }
    }
    if (bareCount == 1) return ToVariant(_brain->GetSlot(uint32_t(bare)));
    return godot::Variant();
}

godot::String RigExecBrain::get_active_state(const godot::String &machine) const {
    if (!_brain) return "";
    const brain::Program &program = _brain->GetProgram();
    uint32_t m = program.entryMachine;
    if (!machine.is_empty()) {
        m = brain::kNone;
        for (size_t i = 0; i < program.machines.size(); ++i) {
            if (LabelMatches(program.machines[i].label, machine)) {
                m = uint32_t(i);
                break;
            }
        }
    }
    if (m >= program.machines.size()) return "";
    const uint32_t state = _brain->GetActiveState(m);
    return state < program.states.size() ? BrainLabelName(program.states[state].label)
                                         : godot::String();
}

godot::Dictionary RigExecBrain::get_active_states() const {
    godot::Dictionary out;
    if (!_brain) return out;
    const brain::Program &program = _brain->GetProgram();
    for (size_t m = 0; m < program.machines.size(); ++m) {
        const uint32_t state = _brain->GetActiveState(uint32_t(m));
        out[BrainLabelName(program.machines[m].label)] =
            state < program.states.size() ? BrainLabelName(program.states[state].label)
                                          : godot::String();
    }
    return out;
}

int64_t RigExecBrain::get_tick() const { return _brain ? int64_t(_brain->GetTick()) : 0; }
double RigExecBrain::get_dt() const { return _brain ? double(_brain->GetDt()) : 0.0; }

} // namespace rigexec
