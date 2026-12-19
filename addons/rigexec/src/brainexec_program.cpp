#include "brainexec_program.h"

#include "brainBinary/binary.h"
#include "brainBinary/program.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cinttypes>
#include <cstdio>

namespace rigexec {

namespace {

const char *SensorKindName(brain::SensorKind kind) {
    switch (kind) {
    case brain::SensorKind::Sight: return "sight";
    case brain::SensorKind::Hearing: return "hearing";
    case brain::SensorKind::NavQuery: return "navQuery";
    case brain::SensorKind::Raycast: return "raycast";
    case brain::SensorKind::Proximity: return "proximity";
    }
    return "unknown";
}

const char *OutputKindName(brain::OutputKind kind) {
    switch (kind) {
    case brain::OutputKind::RigBinding: return "rigBinding";
    case brain::OutputKind::LayerDrive: return "layerDrive";
    case brain::OutputKind::Event: return "event";
    case brain::OutputKind::Locomotion: return "locomotion";
    }
    return "unknown";
}

const char *SemanticName(brain::ChannelSemantic semantic) {
    switch (semantic) {
    case brain::ChannelSemantic::Custom: return "custom";
    case brain::ChannelSemantic::Move: return "move";
    case brain::ChannelSemantic::Look: return "look";
    case brain::ChannelSemantic::Action: return "action";
    }
    return "unknown";
}

} // namespace

godot::String BrainLabelName(const std::string &label) {
    const size_t slash = label.rfind('/');
    const std::string leaf =
        slash == std::string::npos ? label : label.substr(slash + 1);
    return godot::String::utf8(leaf.c_str());
}

void BrainExecProgram::_bind_methods() {
    godot::ClassDB::bind_static_method("BrainExecProgram",
                                       godot::D_METHOD("load_file", "path"),
                                       &BrainExecProgram::load_file);
    godot::ClassDB::bind_method(godot::D_METHOD("set_data", "data"),
                                &BrainExecProgram::set_data);
    godot::ClassDB::bind_method(godot::D_METHOD("get_data"),
                                &BrainExecProgram::get_data);
    godot::ClassDB::bind_method(godot::D_METHOD("is_valid"),
                                &BrainExecProgram::is_valid);
    godot::ClassDB::bind_method(godot::D_METHOD("get_error"),
                                &BrainExecProgram::get_error);
    godot::ClassDB::bind_method(godot::D_METHOD("get_tick_rate"),
                                &BrainExecProgram::get_tick_rate);
    godot::ClassDB::bind_method(godot::D_METHOD("get_meters_per_unit"),
                                &BrainExecProgram::get_meters_per_unit);
    godot::ClassDB::bind_method(godot::D_METHOD("get_up_axis"),
                                &BrainExecProgram::get_up_axis);
    godot::ClassDB::bind_method(godot::D_METHOD("get_rig_pin"),
                                &BrainExecProgram::get_rig_pin);
    godot::ClassDB::bind_method(godot::D_METHOD("get_channels"),
                                &BrainExecProgram::get_channels);
    godot::ClassDB::bind_method(godot::D_METHOD("get_sources"),
                                &BrainExecProgram::get_sources);
    godot::ClassDB::bind_method(godot::D_METHOD("get_outputs"),
                                &BrainExecProgram::get_outputs);
    godot::ClassDB::bind_method(godot::D_METHOD("get_machines"),
                                &BrainExecProgram::get_machines);
    godot::ClassDB::bind_method(godot::D_METHOD("get_sensors"),
                                &BrainExecProgram::get_sensors);
    godot::ClassDB::bind_method(godot::D_METHOD("get_tap_count"),
                                &BrainExecProgram::get_tap_count);
    ADD_PROPERTY(godot::PropertyInfo(godot::Variant::PACKED_BYTE_ARRAY, "data"),
                 "set_data", "get_data");
}

godot::Ref<BrainExecProgram> BrainExecProgram::load_file(const godot::String &path) {
    const godot::PackedByteArray bytes = godot::FileAccess::get_file_as_bytes(path);
    if (bytes.is_empty()) {
        godot::UtilityFunctions::push_error("brainexec: cannot read " + path);
        return godot::Ref<BrainExecProgram>();
    }
    godot::Ref<BrainExecProgram> program;
    program.instantiate();
    program->set_data(bytes);
    if (!program->is_valid()) {
        godot::UtilityFunctions::push_error("brainexec: " + path + ": " +
                                            program->get_error());
        return godot::Ref<BrainExecProgram>();
    }
    return program;
}

void BrainExecProgram::set_data(const godot::PackedByteArray &data) {
    _data = data;
    _program.reset();
    _error = "";
    if (_data.is_empty()) {
        _error = "no .brainexec data";
        emit_changed();
        return;
    }
    auto program = std::make_shared<brain::Program>();
    std::string why;
    if (!brain::ReadProgram(_data.ptr(), size_t(_data.size()), program.get(), &why)) {
        _error = godot::String::utf8(why.c_str());
    } else {
        _program = std::move(program);
    }
    emit_changed();
}

godot::PackedByteArray BrainExecProgram::get_data() const { return _data; }

double BrainExecProgram::get_tick_rate() const {
    return _program ? _program->tickRate : 0.0;
}

double BrainExecProgram::get_meters_per_unit() const {
    return _program ? _program->metersPerUnit : 0.0;
}

godot::String BrainExecProgram::get_up_axis() const {
    if (!_program) return "";
    return _program->upAxis == brain::UpAxis::Z ? "Z" : "Y";
}

godot::Dictionary BrainExecProgram::get_rig_pin() const {
    godot::Dictionary pin;
    if (!_program) return pin;
    char hash[32];
    std::snprintf(hash, sizeof hash, "%016" PRIx64, _program->rig.tableHash);
    pin["format"] = int64_t(_program->rig.rigexecFormatVersion);
    pin["registry_abi"] = int64_t(_program->rig.registryAbiVersion);
    pin["table_hash"] = _program->rig.tableHash ? godot::String(hash) : godot::String("0");
    return pin;
}

godot::Array BrainExecProgram::get_channels() const {
    godot::Array out;
    if (!_program) return out;
    for (const brain::ChannelDef &c : _program->channels) {
        godot::Dictionary entry;
        entry["name"] = BrainLabelName(c.label);
        entry["type"] = brain::ValueTypeName(c.type);
        entry["direction"] = c.direction == brain::ChannelDirection::In ? "in" : "out";
        entry["semantic"] = SemanticName(c.semantic);
        out.push_back(entry);
    }
    return out;
}

godot::PackedStringArray BrainExecProgram::get_sources() const {
    godot::PackedStringArray out;
    if (!_program) return out;
    for (const brain::SourceDef &s : _program->sources)
        out.push_back(BrainLabelName(s.label));
    return out;
}

godot::Array BrainExecProgram::get_outputs() const {
    godot::Array out;
    if (!_program) return out;
    for (const brain::OutputDef &o : _program->outputs) {
        godot::Dictionary entry;
        entry["name"] = BrainLabelName(o.label);
        entry["kind"] = OutputKindName(o.kind);
        out.push_back(entry);
    }
    return out;
}

godot::Array BrainExecProgram::get_machines() const {
    godot::Array out;
    if (!_program) return out;
    for (const brain::MachineDef &m : _program->machines) {
        godot::Dictionary entry;
        godot::PackedStringArray states;
        for (uint32_t s : m.states) {
            if (s < _program->states.size())
                states.push_back(BrainLabelName(_program->states[s].label));
        }
        entry["name"] = BrainLabelName(m.label);
        entry["states"] = states;
        out.push_back(entry);
    }
    return out;
}

godot::Array BrainExecProgram::get_sensors() const {
    godot::Array out;
    if (!_program) return out;
    for (const brain::SensorDef &s : _program->sensors) {
        godot::Dictionary entry;
        godot::PackedStringArray tags;
        for (const std::string &tag : s.filterTags)
            tags.push_back(godot::String::utf8(tag.c_str()));
        entry["name"] = BrainLabelName(s.label);
        entry["kind"] = SensorKindName(s.kind);
        entry["range"] = s.range;
        entry["fov"] = s.fov;
        entry["tags"] = tags;
        entry["result_type"] = s.resultSlot < _program->slots.size()
                                   ? brain::ValueTypeName(_program->slots[s.resultSlot].type)
                                   : "unknown";
        out.push_back(entry);
    }
    return out;
}

int BrainExecProgram::get_tap_count() const {
    return _program ? int(_program->taps.size()) : 0;
}

} // namespace rigexec
