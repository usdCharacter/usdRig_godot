// BrainExecProgram: a Resource wrapping the bytes of a compiled .brainexec
// (usdCharBehaviors' brainc output) and the program read from them. The
// editor import plugin builds it from a .brainexec file; scripts can also
// read one at run time with BrainExecProgram.load_file(path).
//
// Reading needs no rig: the program names the rig it was compiled against
// by its pin (the .rigexec format, the op registry ABI and the hash of the
// rig's host input and op output tables), and RigExecBrain checks that pin
// against its RigExecPlayer's file when it starts.

#ifndef BRAINEXEC_PROGRAM_H
#define BRAINEXEC_PROGRAM_H

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <memory>

namespace brain {
struct Program;
}

namespace rigexec {

class BrainExecProgram : public godot::Resource {
    GDCLASS(BrainExecProgram, godot::Resource);

protected:
    static void _bind_methods();

public:
    BrainExecProgram() = default;
    ~BrainExecProgram() override = default;

    // Reads a .brainexec file. Null with the reason pushed as an error when
    // the file cannot be read or is not a program this build reads.
    static godot::Ref<BrainExecProgram> load_file(const godot::String &path);

    // The whole .brainexec file. Setting it reads the program at once.
    void set_data(const godot::PackedByteArray &data);
    godot::PackedByteArray get_data() const;

    bool is_valid() const { return bool(_program); }
    godot::String get_error() const { return _error; }

    double get_tick_rate() const;
    // UsdGeom metersPerUnit and upAxis ("Y" or "Z") of the stage the
    // program was compiled from. Rig values and sensor origins are in
    // these units.
    double get_meters_per_unit() const;
    godot::String get_up_axis() const;
    // {format, registry_abi, table_hash (hex text)}; table_hash "0" for a
    // brain compiled against no rig.
    godot::Dictionary get_rig_pin() const;

    // Each entry {name, type, direction ("in"/"out"), semantic}.
    godot::Array get_channels() const;
    // Source names, in index order (the source argument of push_input).
    godot::PackedStringArray get_sources() const;
    // Each entry {name, kind}.
    godot::Array get_outputs() const;
    // Each entry {name, states: PackedStringArray}.
    godot::Array get_machines() const;
    // Each entry {name, kind, range, fov, tags, result_type}.
    godot::Array get_sensors() const;
    int get_tap_count() const;

    // The program read from the bytes; null when they were refused.
    std::shared_ptr<const brain::Program> program() const { return _program; }

private:
    godot::PackedByteArray _data;
    std::shared_ptr<const brain::Program> _program;
    godot::String _error;
};

// A label as names are matched: the last path element of a prim path
// label, the label itself otherwise.
godot::String BrainLabelName(const std::string &label);

} // namespace rigexec

#endif // BRAINEXEC_PROGRAM_H
