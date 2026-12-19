extends Node3D

# The tutorial ball driven by a compiled usdBrain controller
# (usdCharBehaviors examples/ball/ball_controller.usda, compiled to
# ball_controller.brainexec against rolling_ball.rigexec).
#
# The game's part is small: it pushes the stick (Move, from the Player
# source) and the body's real velocity (Velocity, from the Body source),
# and Spin and Jump as events. RigExecBrain does the rest: its capsule
# Locomotion moves the CharacterBody3D, and its rig bindings write the
# ball's orientation (rolled on from where it is, never snapped to a
# heading), spin, squash and hop into the rig, which the
# RigExecPlayer then evaluates and renders.
#
# WASD or arrows roll, E spins, Space hops, R resets.

@onready var body: CharacterBody3D = $Body
@onready var player: RigExecPlayer = $Body/RigExecPlayer
@onready var brain: RigExecBrain = $Brain

# Set by a recording script in place of the keyboard.
var use_keyboard := true
var stick := Vector2.ZERO
var state_label: Label
var event_label: Label
var events: Array[String] = []
var ok := false

func _ready() -> void:
	_build_world()
	_build_hud()
	brain.brain_event.connect(_on_brain_event)
	brain.state_changed.connect(_on_state_changed)
	if not brain.start():
		state_label.text = "Brain did not start: " + brain.get_last_error()
		push_error(state_label.text)
		set_physics_process(false)
		return
	ok = true
	_on_state_changed("Main", brain.get_active_state("Main"))

func spin() -> void:
	brain.push_input("Spin", true, "Player")

func jump() -> void:
	brain.push_input("Jump", true, "Player")

func _unhandled_key_input(event: InputEvent) -> void:
	if not use_keyboard or not (event is InputEventKey) or not event.pressed or event.echo:
		return
	match event.physical_keycode:
		KEY_E:
			spin()
		KEY_SPACE:
			jump()
		KEY_R:
			body.position = Vector3(0, 1, 0)
			body.velocity = Vector3.ZERO

func _physics_process(delta: float) -> void:
	if use_keyboard:
		stick = Vector2(
			float(Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT))
				- float(Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT)),
			float(Input.is_physical_key_pressed(KEY_S) or Input.is_physical_key_pressed(KEY_DOWN))
				- float(Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP)))
	var move := stick.limit_length(1.0)
	brain.push_input("Move", move, "Player")
	brain.push_input("Velocity", Vector2(body.velocity.x, body.velocity.z), "Body")
	brain.advance(delta)
	_update_hud()

func _on_brain_event(event_name: String, phase: int, _payload: Array) -> void:
	events.push_front(event_name)
	events.resize(mini(events.size(), 4))

func _on_state_changed(machine: String, state: String) -> void:
	if state_label:
		state_label.text = "%s: %s" % [machine, state]

func _update_hud() -> void:
	var speed := Vector2(body.velocity.x, body.velocity.z).length()
	event_label.text = "speed %.1f m/s   tick %d\nevents: %s" % [
		speed, brain.get_tick(), ", ".join(events)]

func _material(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = 0.6
	return m

func _box(at: Vector3, size: Vector3, color: Color) -> void:
	var solid := StaticBody3D.new()
	add_child(solid)
	solid.position = at
	var mesh := MeshInstance3D.new()
	var shape := BoxMesh.new()
	shape.size = size
	mesh.mesh = shape
	mesh.material_override = _material(color)
	solid.add_child(mesh)
	var collision := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	collision.shape = box
	solid.add_child(collision)

func _build_world() -> void:
	var environment := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color("101b30")
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("aecae1")
	env.ambient_light_energy = 0.65
	environment.environment = env
	add_child(environment)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-55, -35, 0)
	light.shadow_enabled = true
	add_child(light)
	_box(Vector3(0, -0.5, 0), Vector3(40, 1, 40), Color("31506b"))
	for x in [-20.5, 20.5]:
		_box(Vector3(x, 1, 0), Vector3(1, 2, 42), Color("5b7c99"))
	for z in [-20.5, 20.5]:
		_box(Vector3(0, 1, z), Vector3(42, 2, 1), Color("5b7c99"))
	for at in [Vector3(-6, 1, -5), Vector3(7, 1, 3), Vector3(-3, 1, 8)]:
		_box(at, Vector3(2, 2, 2), Color("c98b45"))
	var camera := Camera3D.new()
	camera.position = Vector3(0, 14, 16)
	camera.rotation_degrees = Vector3(-42, 0, 0)
	camera.fov = 55
	add_child(camera)

func _build_hud() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	state_label = Label.new()
	state_label.position = Vector2(20, 16)
	state_label.add_theme_font_size_override("font_size", 26)
	layer.add_child(state_label)
	event_label = Label.new()
	event_label.position = Vector2(20, 54)
	event_label.add_theme_font_size_override("font_size", 18)
	layer.add_child(event_label)
	var help := Label.new()
	help.text = "WASD roll   E spin   Space hop   R reset   (usdBrain ball_controller)"
	help.position = Vector2(20, 760)
	help.add_theme_font_size_override("font_size", 16)
	layer.add_child(help)
