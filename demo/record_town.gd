extends SceneTree

# Deterministic capture of town.tscn with the live breakdown panel. The
# recorder only sets how fast the game clock runs: slowly while the
# villager walks, so the walk fits before the next errand's hour, and
# quickly while it works, so a whole day fits in a couple of minutes. The
# brain picks every errand, path and gesture itself.
# Godot --path demo --write-movie town.avi --fixed-fps 30 --script record_town.gd

const WALK_SPEED := 1.0 / 40.0 # game hours a second while walking
const WORK_SPEED := 1.0 / 1.6 # while working or at home
const WORK_HOLD := 3.0 # seconds of each gesture at normal speed first
const END_HOUR := 22.6
const MAX_TIME := 170.0

var game
var panel: BrainBreakdown
var time := 0.0
var last_state := ""
var state_time := 0.0
var wrapped := false
var last_hour := 0.0

func _initialize() -> void:
	call_deferred("start")

func start() -> void:
	root.msaa_3d = Viewport.MSAA_4X
	game = load("res://town.tscn").instantiate()
	root.add_child(game)
	panel = BrainBreakdown.new()
	root.add_child(panel)
	# The scene's own labels repeat what the panel shows; the clock stays.
	game.errand_label.visible = false
	game.event_label.visible = false
	panel.setup(game.brain, "town_npc.brainexec", "biped.rigexec", [
		["clock", "clock"], ["errand", "errand"], ["steer", "steer"], ["velocity", "velocity"]])

func _physics_process(delta: float) -> bool:
	if game == null or panel == null or not game.ok:
		return game != null and time > 5.0
	time += delta
	var day: String = game.brain.get_active_state("Day")
	var inner: String = game.brain.get_active_state("Day/%s/Errand" % day)
	var state := day + "/" + inner
	if state != last_state:
		print("%6.1f s  %05.2f h  %s" % [time, game.hour, state])
		last_state = state
		state_time = 0.0
	state_time += delta
	var walking := inner == "Walk"
	if walking or state_time < WORK_HOLD:
		game.hours_per_second = WALK_SPEED
	else:
		game.hours_per_second = WORK_SPEED
	panel.state_rows = [["Day", day], [day + " ->", inner]]
	var path = game.brain.get_slot(day.to_lower() + "Path")
	if path != null:
		panel.state_rows.append(["nav path", "%.1f m to %s" % [float(path) * 0.01, day]])
	panel.inputs = {"Clock": game.hour,
		"Velocity": Vector2(game.villager.velocity.x, game.villager.velocity.z) * 100.0}
	if walking:
		panel.caption = "Goal %s wins at this hour -> Walk: navQuery sensor path -> Steer -> slot:steer -> capsule" % day
	elif day == "Home":
		panel.caption = "Home: sit, slump and doze bindings until the next errand's goal wins"
	else:
		panel.caption = "Arrived event -> Work: the %s gesture through its rig bindings" % day.to_lower()
	if game.hour < last_hour:
		wrapped = true
	last_hour = game.hour
	return (game.hour >= END_HOUR and not wrapped and time > 10.0 and inner == "Work"
		and state_time > WORK_HOLD + 1.0) or time >= MAX_TIME
