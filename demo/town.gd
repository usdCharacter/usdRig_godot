extends Node3D

# A townsperson: usdRig's biped driven by a compiled usdBrain NPC
# (usdCharBehaviors examples/town/town_npc.usda, compiled to
# town_npc.brainexec against biped.rigexec).
#
# The game keeps the clock and the world. It pushes the hour (Clock, from
# the World source) and the body's velocity in centimetres a second
# (Velocity, from the Body source). The brain picks the errand of the hour,
# asks for the path to it through its navQuery sensors (answered here by
# RigExecBrain from the NavigationServer, finding each place by its group:
# home, well, market, smithy, tavern), walks there with its capsule
# Locomotion and works. Its rig bindings animate the biped's controls: a
# procedural walk and the gesture of each place.
#
# biped.rigexec is a program-only bake, so the biped is drawn here from its
# evaluated deform joints, one rod per bone.
#
# Keys: + and - change how fast the day goes, 1 to 5 jump to an errand's hour.

const HOURS_PER_SECOND_DEFAULT := 1.0 / 6.0 # one game hour every 6 s
const PLACES := {
	"home": {"label": "Home", "at": Vector3(-14, 0, 10), "door": Vector3(-14, 0, 6.6),
		"size": Vector3(6, 4, 5), "color": Color("8a6f52"), "hour": 22.0},
	"well": {"label": "Well", "at": Vector3(2, 0, 2), "door": Vector3(2, 0, 3.4),
		"size": Vector3(1.6, 1.0, 1.6), "color": Color("6f7f8f"), "hour": 6.5},
	"market": {"label": "Market", "at": Vector3(14, 0, -6), "door": Vector3(11.2, 0, -6),
		"size": Vector3(4, 2.4, 6), "color": Color("c9a24a"), "hour": 9.0},
	"smithy": {"label": "Smithy", "at": Vector3(-12, 0, -12), "door": Vector3(-12, 0, -8.6),
		"size": Vector3(6, 3.5, 5), "color": Color("5a5f66"), "hour": 13.0},
	"tavern": {"label": "Tavern", "at": Vector3(12, 0, 12), "door": Vector3(8.6, 0, 12),
		"size": Vector3(5, 4.5, 7), "color": Color("7d3f2e"), "hour": 17.5},
}
const ERRANDS := ["Home", "Well", "Market", "Smithy", "Tavern"]

@onready var villager: CharacterBody3D = $Villager
@onready var player: RigExecPlayer = $Villager/Rig/RigExecPlayer
@onready var brain: RigExecBrain = $Brain
@onready var region: NavigationRegion3D = $NavigationRegion3D

@export var start_hour := 5.8
var hour := 5.8
var hours_per_second := HOURS_PER_SECOND_DEFAULT
var bones: MultiMeshInstance3D
var bone_pairs: Array = [] # [joint index, parent joint index]
var camera: Camera3D
var clock_label: Label
var errand_label: Label
var event_label: Label
var events: Array[String] = []
var ok := false

func _ready() -> void:
	hour = start_hour
	_build_world()
	_build_hud()
	region.bake_navigation_mesh(false)
	brain.brain_event.connect(_on_brain_event)
	brain.state_changed.connect(_on_state_changed)
	if not player.evaluate():
		_fail("The biped did not evaluate: " + player.get_last_error())
		return
	if not player.has_presentation():
		_build_bones()
	if not brain.start():
		_fail("The brain did not start: " + brain.get_last_error())
		return
	ok = true

func _fail(message: String) -> void:
	errand_label.text = message
	push_error(message)
	set_physics_process(false)

func jump_to(errand: int) -> void:
	hour = PLACES[ERRANDS[errand].to_lower()]["hour"]

func _unhandled_key_input(event: InputEvent) -> void:
	if not (event is InputEventKey) or not event.pressed or event.echo:
		return
	match event.physical_keycode:
		KEY_EQUAL, KEY_KP_ADD:
			hours_per_second *= 2.0
		KEY_MINUS, KEY_KP_SUBTRACT:
			hours_per_second *= 0.5
		KEY_1, KEY_2, KEY_3, KEY_4, KEY_5:
			jump_to(event.physical_keycode - KEY_1)

func _physics_process(delta: float) -> void:
	hour = fmod(hour + hours_per_second * delta, 24.0)
	brain.push_input("Clock", hour, "World")
	# The stage is in centimetres: Godot's metres times 100.
	brain.push_input("Velocity", Vector2(villager.velocity.x, villager.velocity.z) * 100.0, "Body")
	brain.advance(delta)
	_draw_bones()
	_update_hud()
	_follow(delta)

# The camera stands on the side of the villager away from the nearest
# building, so no building comes between them.
var _away := Vector3(0, 0, 1)

func _follow(delta: float) -> void:
	var nearest := Vector3.ZERO
	var best := INF
	for tag in PLACES:
		var at: Vector3 = PLACES[tag]["at"]
		var d := Vector2(at.x - villager.position.x, at.z - villager.position.z).length()
		if d < best:
			best = d
			nearest = at
	var away := villager.position - nearest
	away.y = 0
	if away.length() > 0.01:
		_away = _away.slerp(away.normalized(), minf(1.0, 0.8 * delta)).normalized()
	var target := villager.position + _away * 4.6 + Vector3(0, 2.8, 0)
	camera.position = camera.position.lerp(target, minf(1.0, 2.0 * delta))
	camera.look_at(villager.position + Vector3(0, 0.9, 0))

func errand_name() -> String:
	var value = brain.get_out_channel("Errand")
	if value == null:
		return "?"
	return ERRANDS[clampi(int(round(float(value))), 0, ERRANDS.size() - 1)]

func _on_brain_event(event_name: String, _phase: int, payload: Array) -> void:
	var where := ""
	if payload.size() > 0:
		where = " " + ERRANDS[clampi(int(round(float(payload[0]))), 0, ERRANDS.size() - 1)]
	events.push_front("%02d:%02d %s%s" % [int(hour), int(fmod(hour, 1.0) * 60.0), event_name, where])
	events.resize(mini(events.size(), 5))

func _on_state_changed(_machine: String, _state: String) -> void:
	pass

func _update_hud() -> void:
	clock_label.text = "%02d:%02d" % [int(hour), int(fmod(hour, 1.0) * 60.0)]
	var states: Array = []
	var active: Dictionary = brain.get_active_states()
	for machine in active:
		if String(machine) == "Day" or String(machine).ends_with("Errand"):
			states.append(String(active[machine]))
	var speed := Vector2(villager.velocity.x, villager.velocity.z).length()
	errand_label.text = "Errand: %s   %s   %.2f m/s" % [errand_name(), " / ".join(states), speed]
	event_label.text = "\n".join(events)

# --- the biped, drawn from its deform joints ---------------------------------

func _build_bones() -> void:
	var paths: Array = player.character.get_joint_paths()
	var index := {}
	for i in paths.size():
		index[String(paths[i])] = i
	for i in paths.size():
		var path := String(paths[i])
		if not path.get_file().ends_with("_def"):
			continue
		var parent := path.get_base_dir()
		while parent.length() > 1:
			if index.has(parent) and parent.get_file().ends_with("_def"):
				bone_pairs.append([i, index[parent]])
				break
			parent = parent.get_base_dir()
	var rod := CylinderMesh.new()
	rod.top_radius = 4.0
	rod.bottom_radius = 4.0
	rod.height = 1.0
	rod.radial_segments = 8
	rod.rings = 1
	var material := StandardMaterial3D.new()
	material.albedo_color = Color("e8d2b0")
	material.roughness = 0.7
	rod.material = material
	var multimesh := MultiMesh.new()
	multimesh.transform_format = MultiMesh.TRANSFORM_3D
	multimesh.mesh = rod
	multimesh.instance_count = bone_pairs.size()
	bones = MultiMeshInstance3D.new()
	bones.multimesh = multimesh
	$Villager/Rig.add_child(bones)

func _draw_bones() -> void:
	if bones == null:
		return
	var poses: Array = player.get_joint_pose_transforms()
	var multimesh := bones.multimesh
	for b in bone_pairs.size():
		var a: Vector3 = poses[bone_pairs[b][0]].origin
		var c: Vector3 = poses[bone_pairs[b][1]].origin
		var along := a - c
		var length := along.length()
		if length < 0.01:
			multimesh.set_instance_transform(b, Transform3D(Basis().scaled(Vector3.ZERO), c))
			continue
		var y := along / length
		var x := y.cross(Vector3.FORWARD if absf(y.z) < 0.9 else Vector3.RIGHT).normalized()
		var z := x.cross(y)
		var basis := Basis(x, y * length, z)
		multimesh.set_instance_transform(b, Transform3D(basis, (a + c) * 0.5))

# --- the town ----------------------------------------------------------------

func _material(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = 0.8
	return m

func _solid(parent: Node, at: Vector3, size: Vector3, color: Color) -> void:
	var solid := StaticBody3D.new()
	parent.add_child(solid)
	solid.position = at
	var mesh := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = size
	mesh.mesh = box
	mesh.material_override = _material(color)
	solid.add_child(mesh)
	var collision := CollisionShape3D.new()
	var shape := BoxShape3D.new()
	shape.size = size
	collision.shape = shape
	solid.add_child(collision)

func _build_world() -> void:
	var environment := WorldEnvironment.new()
	var env := Environment.new()
	# A sky, so the biped's skin (metallic 0.5 in Biped.usda) has something
	# to reflect; with a flat colour it renders nearly black.
	var sky_material := ProceduralSkyMaterial.new()
	sky_material.sky_top_color = Color("6f9fd0")
	sky_material.sky_horizon_color = Color("c9dceb")
	sky_material.ground_horizon_color = Color("c9dceb")
	sky_material.ground_bottom_color = Color("8a8f80")
	var sky := Sky.new()
	sky.sky_material = sky_material
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_energy = 0.8
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.environment = env
	add_child(environment)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, -30, 0)
	sun.shadow_enabled = true
	add_child(sun)

	var mesh := NavigationMesh.new()
	mesh.agent_radius = 0.4
	mesh.agent_height = 1.8
	mesh.cell_size = 0.2
	mesh.cell_height = 0.2
	mesh.geometry_parsed_geometry_type = NavigationMesh.PARSED_GEOMETRY_STATIC_COLLIDERS
	region.navigation_mesh = mesh
	_solid(region, Vector3(0, -0.5, 0), Vector3(48, 1, 48), Color("6d8f4e"))
	# A paved square around the well.
	_solid(region, Vector3(2, 0.01, 2), Vector3(10, 0.02, 10), Color("a89f8c"))
	for tag in PLACES:
		var place: Dictionary = PLACES[tag]
		var size: Vector3 = place["size"]
		_solid(region, place["at"] + Vector3(0, size.y * 0.5, 0), size, place["color"])
		var sign := Label3D.new()
		sign.text = place["label"]
		sign.font_size = 96
		sign.billboard = BaseMaterial3D.BILLBOARD_ENABLED
		sign.position = place["at"] + Vector3(0, size.y + 0.8, 0)
		add_child(sign)
		var marker := Node3D.new()
		marker.name = String(place["label"]) + "Door"
		marker.position = place["door"]
		add_child(marker)
		marker.add_to_group(tag)
	camera = Camera3D.new()
	camera.fov = 45
	camera.position = Vector3(0, 9, 12)
	add_child(camera)

func _build_hud() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	clock_label = Label.new()
	clock_label.position = Vector2(20, 12)
	clock_label.add_theme_font_size_override("font_size", 40)
	layer.add_child(clock_label)
	errand_label = Label.new()
	errand_label.position = Vector2(20, 64)
	errand_label.add_theme_font_size_override("font_size", 20)
	layer.add_child(errand_label)
	event_label = Label.new()
	event_label.position = Vector2(20, 100)
	event_label.add_theme_font_size_override("font_size", 16)
	layer.add_child(event_label)
	var help := Label.new()
	help.text = "1-5 jump to an errand's hour   + / - day speed   (usdBrain town_npc)"
	help.position = Vector2(20, 760)
	help.add_theme_font_size_override("font_size", 16)
	layer.add_child(help)
