@tool
extends EditorImportPlugin

# Editor-only .brainexec importer: reads a brain compiled by
# usdCharBehaviors' brainc and saves a BrainExecProgram resource. The rig
# pin is checked later, against the RigExecPlayer a RigExecBrain drives,
# because the program alone does not say which .rigexec file it is for.

func _get_importer_name() -> String:
	return "rigexec.brainexec"


func _get_visible_name() -> String:
	return "BrainExec Program"


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["brainexec"])


func _get_save_extension() -> String:
	return "res"


func _get_resource_type() -> String:
	return "BrainExecProgram"


func _get_format_version() -> int:
	return 1


func _get_preset_count() -> int:
	return 1


func _get_preset_name(_preset_index: int) -> String:
	return "Default"


func _get_import_options(_path: String, _preset_index: int) -> Array:
	return []


func _get_option_visibility(
	_path: String, _option_name: StringName, _options: Dictionary
) -> bool:
	return false


func _get_priority() -> float:
	return 1.0


func _get_import_order() -> int:
	return 0


func _import(
	source_file: String, save_path: String, _options: Dictionary,
	_platform_variants: Array, _gen_files: Array
) -> Error:
	var data := FileAccess.get_file_as_bytes(source_file)
	if data.is_empty():
		printerr("brainexec: cannot read ", source_file)
		return ERR_FILE_CANT_READ
	var program := BrainExecProgram.new()
	program.set_data(data)
	if not program.is_valid():
		printerr("brainexec: ", source_file, ": ", program.get_error())
		return ERR_PARSE_ERROR
	return ResourceSaver.save(
		program, save_path + "." + _get_save_extension())
