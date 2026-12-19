// RigExecBrain: runs a compiled usdCharBehaviors brain (.brainexec, a
// BrainExecProgram) over a RigExecPlayer's rig.
//
// Each physics frame the node runs the brain's fixed ticks that fit in the
// frame (Program tick rate, at most max_ticks_per_frame). One tick:
//
//   1. the brain reads its input channels, runs its ops, state machines and
//      goals, and writes its RigBinding and LayerDrive outputs straight into
//      the player's rig host inputs (brainRig's RigHost over the player's
//      RigExecRuntimeReader), then commits them;
//   2. capsule Locomotion outputs move the body node (a CharacterBody3D
//      through velocity and move_and_slide, any other Node3D by translation);
//   3. sensors are answered (sensor_handler first, then the built-in queries
//      over node groups named by the sensor's filter tags);
//   4. events and state changes are queued, then emitted as signals after
//      the tick;
//   5. when the program reads taps, the rig is evaluated and its published
//      op outputs feed the taps for the next tick.
//
// After the frame's ticks the player is evaluated once (when no tap already
// did) so its geometry, skeleton and joint getters show the new pose.
//
// The program must be compiled against the player's rig: start() refuses a
// program whose rig pin (format, registry ABI, table hash) does not match.
//
// Units and axes: the brain converts nothing. Capsule velocities and sensor
// offsets are in the program's units in the body's local axes; world_scale
// is how many Godot units one program unit is.

#ifndef RIGEXEC_BRAIN_H
#define RIGEXEC_BRAIN_H

#include "brainexec_program.h"

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace brain {
class Brain;
class RigHost;
class TapReader;
}

namespace godot {
class Node3D;
}

namespace rigexec {

class RigExecPlayer;
class BrainEngineHost;

class RigExecBrain : public godot::Node {
    GDCLASS(RigExecBrain, godot::Node);

protected:
    static void _bind_methods();
    void _notification(int what);

public:
    RigExecBrain();
    ~RigExecBrain() override;

    void set_program(const godot::Ref<BrainExecProgram> &program);
    godot::Ref<BrainExecProgram> get_program() const;
    void set_player_path(const godot::NodePath &path);
    godot::NodePath get_player_path() const;
    void set_body_path(const godot::NodePath &path);
    godot::NodePath get_body_path() const;
    void set_autostart(bool on) { _autostart = on; }
    bool get_autostart() const { return _autostart; }
    void set_autotick(bool on) { _autotick = on; }
    bool get_autotick() const { return _autotick; }
    void set_seed(int64_t seed) { _seed = seed; }
    int64_t get_seed() const { return _seed; }
    void set_world_scale(double scale) { _world_scale = scale; }
    double get_world_scale() const { return _world_scale; }
    void set_gravity(double gravity) { _gravity = gravity; }
    double get_gravity() const { return _gravity; }
    void set_max_ticks_per_frame(int ticks) { _max_ticks = ticks < 1 ? 1 : ticks; }
    int get_max_ticks_per_frame() const { return _max_ticks; }
    void set_sensor_handler(const godot::Callable &handler) { _sensor_handler = handler; }
    godot::Callable get_sensor_handler() const { return _sensor_handler; }

    // Binds the program to the player's rig and creates the brain. False
    // with the reason in get_last_error(). Called on ready when autostart.
    bool start();
    void stop();
    bool is_running() const;

    // Runs the fixed ticks that fit in delta (what _physics_process does
    // when autotick). Returns the number of ticks run.
    int advance(double delta);
    // Runs exactly one tick.
    bool tick();

    // Writes a value to an input channel by name, from a source by name
    // (the first source when empty). The value converts to the channel's
    // type: bool, int, float, Vector2, Vector3, Quaternion; an event
    // channel takes true.
    bool push_input(const godot::String &channel, const godot::Variant &value,
                    const godot::String &source = "");
    bool set_source_enabled(const godot::String &source, bool enabled);
    // An out channel's value, or null.
    godot::Variant get_out_channel(const godot::String &channel) const;
    // A slot's value by its name (the last element of its label), or null.
    godot::Variant get_slot(const godot::String &name) const;
    // The active state's name of a machine (the entry machine when empty).
    godot::String get_active_state(const godot::String &machine = "") const;
    // Every machine's active state, {machine: state}.
    godot::Dictionary get_active_states() const;
    int64_t get_tick() const;
    double get_dt() const;
    // The last capsule velocity applied, in Godot units per second, world
    // axes.
    godot::Vector3 get_capsule_velocity() const { return _capsule_velocity; }
    godot::String get_last_error() const { return _last_error; }

    // Called by the engine host inside a tick.
    void _on_capsule(uint32_t output, const float velocity[3], float dt);
    bool _on_sensor(uint32_t sensor, void *result, float *confidence);
    void _on_event(uint32_t output, int phase, const void *payload, size_t count);

private:
    RigExecPlayer *_find_player() const;
    godot::Node3D *_find_body() const;
    int _find_channel(const godot::String &name, bool in) const;
    int _find_source(const godot::String &name) const;
    void _apply_capsule(double dt);
    void _flush_signals();
    bool _feed_taps();

    godot::Ref<BrainExecProgram> _program;
    godot::NodePath _player_path;
    godot::NodePath _body_path;
    bool _autostart = true;
    bool _autotick = true;
    int64_t _seed = 0;
    double _world_scale = 1.0;
    double _gravity = 9.8;
    int _max_ticks = 8;
    godot::Callable _sensor_handler;

    std::unique_ptr<BrainEngineHost> _engine_host;
    std::unique_ptr<brain::RigHost> _rig_host;
    std::unique_ptr<brain::Brain> _brain;
    std::unique_ptr<brain::TapReader> _taps;
    RigExecPlayer *_player = nullptr;
    double _accumulator = 0.0;

    // Capsule velocities of this tick (program units, body axes), summed
    // over the active capsule outputs.
    bool _capsule_active = false;
    float _capsule[3] = {0, 0, 0};
    godot::Vector3 _capsule_velocity;

    struct PendingEvent {
        godot::String name;
        int phase = 0;
        godot::Array payload;
    };
    std::vector<PendingEvent> _events;
    std::vector<uint32_t> _last_states;
    std::vector<std::pair<godot::String, godot::String>> _state_changes;
    godot::String _last_error;
};

} // namespace rigexec

#endif // RIGEXEC_BRAIN_H
