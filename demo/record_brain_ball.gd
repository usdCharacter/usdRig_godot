extends SceneTree

# Deterministic capture of brain_ball.tscn with the live breakdown panel.
# The script plays the stick and the E and Space keys through the scene's
# own push methods; the brain does everything else.
# Godot --path demo --write-movie ball.avi --fixed-fps 30 --script record_brain_ball.gd

const WAYPOINTS := [Vector2(-9, 4), Vector2(-9, -9), Vector2(2, -10), Vector2(12, -8),
	Vector2(13, 6), Vector2(3, 12), Vector2(-10, 12), Vector2(-12, 2), Vector2(0, 0)]
# Two wall hits after the tricks: straight into the +X wall, then at an
# angle into the -Z wall, each shown at quarter speed around the impact.
const WALL_A := 30.0
const WALL_B := 34.8
const END := 42.0
const SLOW := 0.25
const SPINS := [12.3, 14.0, 21.0, 25.0]
const HOPS := [16.0, 23.0, 27.0]

var game
var panel: BrainBreakdown
var time := 0.0
var waypoint := 0
var fired := {}
var camera: Camera3D
var shown := {"Spin": -10.0, "Jump": -10.0}
var bumped_at := -10.0
var slow := false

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
	game.brain.brain_event.connect(func(event_name: String, _phase: int, _payload: Array) -> void:
		if event_name == "Bumped":
			bumped_at = time
			if OS.has_environment("BALL_DEBUG"):
				print("Bumped t=%.2f at %s v=%s" % [time, game.body.position, game.body.velocity]))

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
	var wall_shot := time >= WALL_A
	if time >= WALL_A and time < WALL_B:
		# Aim below the crate at (7, 3) so the first thing it meets is the wall.
		var aim := Vector2(25, -2) - Vector2(game.body.position.x, game.body.position.z)
		stick = aim.normalized() if time < WALL_A + 3.8 else Vector2.ZERO
	elif time >= WALL_B and time < END - 1.5:
		stick = Vector2(-0.45, -1).normalized() if time < WALL_B + 5.5 else Vector2.ZERO
	# Quarter speed from just before each hit until the squash is over.
	var near: bool = (time < WALL_B and game.body.position.x > 15.5) or (time >= WALL_B and game.body.position.z < -15.5)
	var want_slow: bool = wall_shot and near and (bumped_at < WALL_A or time - bumped_at < 0.6 or
		(time >= WALL_B and bumped_at < WALL_B))
	if want_slow != slow:
		slow = want_slow
		Engine.time_scale = SLOW if slow else 1.0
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
	if not wall_shot:
		camera.position = camera.position.lerp(target + Vector3(0, 8.5, 10.5), minf(1.0, 3.0 * delta))
		camera.look_at(camera.position + Vector3(0, -8.5, -10.5))
	else:
		# Low, side on to the hit and a little back from the wall, so the
		# squash against it shows: the wall is to the ball's right, left of
		# the panel.
		var side := Vector3(-2.0, 1.5, 6.5) if time < WALL_B else Vector3(6.5, 1.5, 2.0)
		var aim := Vector3(0.5, 0.5, 0) if time < WALL_B else Vector3(0, 0.5, -0.5)
		var real := delta / maxf(Engine.time_scale, 0.01)
		camera.position = camera.position.lerp(target + side, minf(1.0, 2.5 * real))
		camera.look_at(target + aim)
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
	elif time < WALL_A:
		panel.caption = "Stick released: the ball slows to rest and the brain goes back to Idle"
	elif slow:
		panel.caption = "Quarter speed: the collider stops the body, Hit fires Bumped, the ball squashes against the wall"
	elif time < WALL_B:
		panel.caption = "Physics wall: the brain only sees the velocity the engine pushes back"
	else:
		panel.caption = "At an angle: the body slides, only the velocity into the wall is lost, so it squashes along the wall's normal"
	if time >= END:
		Engine.time_scale = 1.0
	return time >= END
