extends CanvasLayer
class_name BrainBreakdown

# A live panel over a brain demo: what the compiled program holds, what the
# game pushes in, the active states, chosen blackboard slots and the events,
# read every frame from the RigExecBrain. A caption line at the bottom says
# what is happening; a recording script sets it.

const PANEL_W := 380.0

var brain: RigExecBrain
var program_name := ""
var rig_name := ""
var slots: Array = [] # [label, slot name]
var inputs := {} # channel -> value, set by the scene each frame
var events: Array[String] = []
var caption := ""
# The BrainBlackboard prim the slots are properties of.
var blackboard := "Memory"
# [label, state] rows in place of every machine, for nested machines that
# share a name; empty shows each machine as the program names it.
var state_rows: Array = []

var _panel: PanelContainer
var _body: RichTextLabel
var _caption: Label
var _strip: Label

func setup(p_brain: RigExecBrain, p_program: String, p_rig: String, p_slots: Array) -> void:
	brain = p_brain
	program_name = p_program
	rig_name = p_rig
	slots = p_slots
	brain.brain_event.connect(_on_event)

func _ready() -> void:
	layer = 10
	_panel = PanelContainer.new()
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.06, 0.09, 0.15, 0.82)
	style.border_color = Color("58a0e6")
	style.border_width_left = 2
	style.corner_radius_top_left = 10
	style.corner_radius_bottom_left = 10
	style.content_margin_left = 16
	style.content_margin_right = 14
	style.content_margin_top = 12
	style.content_margin_bottom = 12
	_panel.add_theme_stylebox_override("panel", style)
	_panel.anchor_left = 1.0
	_panel.anchor_right = 1.0
	_panel.anchor_bottom = 1.0
	_panel.offset_left = -PANEL_W
	_panel.offset_top = 0
	_panel.offset_bottom = -70
	add_child(_panel)
	_body = RichTextLabel.new()
	_body.bbcode_enabled = true
	_body.fit_content = false
	_body.scroll_active = false
	_body.add_theme_font_size_override("normal_font_size", 15)
	_body.add_theme_font_size_override("bold_font_size", 16)
	_body.add_theme_font_size_override("mono_font_size", 14)
	_panel.add_child(_body)

	var bar := ColorRect.new()
	bar.color = Color(0.04, 0.06, 0.1, 0.9)
	bar.anchor_top = 1.0
	bar.anchor_right = 1.0
	bar.anchor_bottom = 1.0
	bar.offset_top = -70
	add_child(bar)
	_caption = Label.new()
	_caption.add_theme_font_size_override("font_size", 22)
	_caption.add_theme_color_override("font_color", Color("ffba5c"))
	_caption.position = Vector2(20, 8)
	bar.add_child(_caption)
	_strip = Label.new()
	_strip.add_theme_font_size_override("font_size", 14)
	_strip.add_theme_color_override("font_color", Color("96a8be"))
	_strip.position = Vector2(20, 42)
	bar.add_child(_strip)

func _on_event(event_name: String, _phase: int, _payload: Array) -> void:
	events.push_front("t%d  %s" % [brain.get_tick(), event_name])
	events.resize(mini(events.size(), 4))

static func _fmt(v) -> String:
	if v == null:
		return "-"
	match typeof(v):
		TYPE_BOOL:
			return "true" if v else "false"
		TYPE_FLOAT:
			return "%.2f" % v
		TYPE_VECTOR2:
			return "(%.2f, %.2f)" % [v.x, v.y]
		TYPE_VECTOR3:
			return "(%.1f, %.1f, %.1f)" % [v.x, v.y, v.z]
	return str(v)

func _process(_delta: float) -> void:
	if brain == null:
		return
	var t := ""
	t += "[b][color=#ffba5c]usdBrain OpenUSD prims, live[/color][/b]\n"
	t += "[color=#96a8be]%s  ·  tick %d @ %d Hz[/color]\n" % [
		program_name, brain.get_tick(), int(round(1.0 / maxf(brain.get_dt(), 0.0001)))]
	t += "\n[b][color=#ffba5c]BrainIntentChannel  (the game pushes)[/color][/b]\n"
	for channel in inputs:
		t += "[code]%-9s[/code] %s\n" % [channel, _fmt(inputs[channel])]
	t += "\n[b][color=#6ec88c]BrainStateMachine  ->  active BrainState[/color][/b]\n"
	var rows := state_rows.duplicate()
	if rows.is_empty():
		var active: Dictionary = brain.get_active_states()
		for machine in active:
			rows.append([String(machine).get_file(), String(active[machine])])
	for row in rows:
		if String(row[1]).is_empty():
			continue
		t += "[code]%-9s[/code] [color=#e6eef7]%s[/color]\n" % [row[0], row[1]]
	t += "\n[b][color=#b08ceb]BrainBlackboard %s  (properties)[/color][/b]\n" % blackboard
	for entry in slots:
		t += "[code]slot:%-9s[/code] %s\n" % [entry[0], _fmt(brain.get_slot(entry[1]))]
	var v: Vector3 = brain.get_capsule_velocity()
	t += "\n[b][color=#58a0e6]BrainLocomotion  (capsule)[/color][/b]\n"
	t += "[code]velocity [/code] (%.2f, %.2f, %.2f)\n" % [v.x, v.y, v.z]
	t += "\n[b][color=#ec78ff]BrainEvent  (fired)[/color][/b]\n"
	for e in events:
		t += "[code]%s[/code]\n" % e
	_body.text = t
	_caption.text = caption
	_strip.text = "%s  ->  RigExecBrain (brainRuntime)  ->  rig inputs  ->  RigExecPlayer (%s)  ->  Godot" % [
		program_name, rig_name]
