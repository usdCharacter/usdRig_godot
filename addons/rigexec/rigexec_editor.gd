@tool
extends EditorPlugin

# Editor side of the rigExec addon: registers the .rigexec and .brainexec
# import plugins.
# Runtime playback needs no editor state -- the player reads bytes -- so
# this file is the only piece the editor loads that a game never does.

var _importer: EditorImportPlugin
var _brain_importer: EditorImportPlugin


func _enter_tree() -> void:
	_importer = preload("rigexec_import.gd").new()
	add_import_plugin(_importer)
	# The brain importer exists only when the extension was built with
	# RigExecBrain (RIGEXEC_GODOT_WITH_BRAIN).
	if ClassDB.class_exists("BrainExecProgram"):
		_brain_importer = load("res://addons/rigexec/brainexec_import.gd").new()
		add_import_plugin(_brain_importer)


func _exit_tree() -> void:
	remove_import_plugin(_importer)
	_importer = null
	if _brain_importer:
		remove_import_plugin(_brain_importer)
		_brain_importer = null
