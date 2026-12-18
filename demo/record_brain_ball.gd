extends SceneTree

# Deterministic capture of brain_ball.tscn with the live breakdown panel.
# The script plays the stick and the E and Space keys through the scene's
# own push methods; the brain does everything else.
# Godot --path demo --write-movie ball.avi --fixed-fps 30 --script record_brain_ball.gd

const WAYPOINTS := [Vector2(-9, 4), Vector2(-9, -9), Vector2(2, -10), Vector2(12, -8),
	Vector2(13, 6), Vector2(3, 12), Vector2(-10, 12), Vector2(-12, 2), Vector2(0, 0)]
const END := 33.0
const SPINS := [12.3, 14.0, 21.0, 25.0]
const HOPS := [16.0, 23.0, 27.0]

var game
var panel: BrainBreakdown
var time := 0.0
var waypoint := 0
var fired := {}
var camera: Camera3D
var shown := {"Spin": -10.0, "Jump": -10.0}

func _initialize() -> void:
	call_deferred("start")

func start() -> void:
	root.msaa_3d = Viewport.MSAA_4X
	game = load("res://brain_ball.tscn").instantiate()
	root.add_child(game)
	game.use_keyboard = false
	# The scene's own labels repeat what the panel shows.
	game.state_label.visible = false
	game.event_label.visible = false
	for child in game.get_children():
		if child is Camera3D:
			camera = child
	# Keep the ball left of the panel.
	camera.h_offset = 2.6
	camera.fov = 50
	panel = BrainBreakdown.new()
	root.add_child(panel)
	panel.setup(game.brain, "ball_controller.brainexec", "rolling_ball.rigexec", [
		["move", "move"], ["velocity", "velocity"], ["drive", "drive"],
		["spin", "spin"], ["jump", "jump"]])

func once(at: float, what: String) -> bool:
	if time >= at and not fired.has(what):
		fired[what] = true
		return true
	return false

func _physics_process(delta: float) -> bool:
	if game == null or panel == null:
		return false
	time += delta
	var stick := Vector2.ZERO
	var rolling := (time > 2.5 and time < 11.0) or (time > 17.5 and time < 28.5)
	if rolling:
		var at := Vector2(game.body.position.x, game.body.position.z)
		var offset: Vector2 = WAYPOINTS[waypoint] - at
		if offset.length() < 1.2:
			waypoint = (waypoint + 1) % WAYPOINTS.size()
		stick = offset.normalized()
	game.stick = stick
	var pushes := {"Spin": false, "Jump": false}
	for at_time in SPINS:
		if once(at_time, "spin%s" % at_time):
			game.spin()
			pushes["Spin"] = true
	for at_time in HOPS:
		if once(at_time, "hop%s" % at_time):
			game.jump()
			pushes["Jump"] = true
	for key in pushes:
		if pushes[key]:
			shown[key] = time
	panel.inputs = {"Move": stick, "Velocity": Vector2(game.body.velocity.x, game.body.velocity.z),
		"Spin": time - shown["Spin"] < 0.3, "Jump": time - shown["Jump"] < 0.3}
	var target: Vector3 = game.body.position
	camera.position = camera.position.lerp(target + Vector3(0, 8.5, 10.5), minf(1.0, 3.0 * delta))
	camera.look_at(camera.position + Vector3(0, -8.5, -10.5))
	if time < 2.5:
		panel.caption = "No stick: the brain sits in Idle and the capsule is at rest"
	elif time < 11.0:
		panel.caption = "Stick -> Move intent -> Drive node -> slot:drive -> capsule Locomotion; roll from real velocity"
	elif time < 12.3:
		panel.caption = "Stick released: friction brings the capsule to rest"
	elif time < 15.5:
		panel.caption = "E pushes the Spin event: Spinning state, 720 degree twirl and squash through rig bindings"
	elif time < 17.5:
		panel.caption = "Space pushes Jump: Hopping state, hop arc and squash, Hopped and Landed events"
	elif time < 28.5:
		panel.caption = "The same brain while rolling: grip drops during a spin, the hop rides over the roll"
	else:
		panel.caption = "Stick released: the ball slows to rest and the brain goes back to Idle"
	return time >= END
