# Roll / Collect — one self-contained rigExec asset

Open project.godot in Godot 4.7+ and press F5. WASD/arrows move, Space hops,
Shift brakes, R resets. Collect six rings and reach the exit.

The reusable rolling_ball.tscn owns a collision body and RigExecPlayer.
The player takes just rolling_ball.rigexec, which embeds the execution
program, deformed-point bindings, subdivision stencils, UVs, material,
original PNG and public controller metadata. No Godot skeleton or loose
mesh/material/texture files are needed.

rolling_ball.gd computes movement and accumulated rolling orientation. Its
only rig inputs are Move.tx/ty/tz and Roll.rx/ry/rz, set through set_control().
evaluate() executes the rig and updates its render geometry. reset_controls()
returns every input to its bake-time default. get_controls() lists the
authored public controls with their defaults and current values.

The source wrapper declares rigExec:exposedAvars and rigExec:publicName on
Move and Roll. Internal USD paths, joints, rest matrices and skinning remain
encapsulated. The skeleton adapter remains available for program-only
.rigexec files; this example does not use it.

The native renderer consumes rigExec's deformed points and baked OpenSubdiv
limit/derivative stencils. Original face-varying UVs and texture bytes are
preserved. Materials use the authored diffuse 0.75, emission 0.5, roughness
0.5, metallic 0, specular 0.35, repeat S and clamp T. Lighting/tonemapping
remain renderer-specific.

Rebuild with sibling usdRig and usd-install, matching USD Python bindings,
numpy in that Python, OpenSubdiv and a C++ toolchain. Close the Godot
editor before setup.

    python demo/setup_rolling.py --build

Omit --build when native libraries are current. Setup exports the
presentation, then bakes the program with it embedded, installs the addon,
imports, and verifies. Intermediate geometry files and presentation.rexp stay
under build/rolling_ball, outside the Godot project.
The exporter currently supports this tutorial's mesh/material graph.

    godot --headless --path demo --script verify_rolling.gd
    mkdir demo/captures
    godot --path demo --fixed-fps 30 --write-movie captures/game.png --script record_rolling.gd

For the material close-up and a rendered seam check at 180 rotation angles:

    godot --path demo --fixed-fps 30 --write-movie captures/material.png --script record_ball_material.gd

These capture lossless PNG sequences at 1280x800 and 30 fps with 4x MSAA.
The material recording also verifies star centering from 12 top-down angles.
Encode either sequence with ffmpeg (replace game with material as needed):

    ffmpeg -framerate 30 -i demo/captures/game%08d.png -filter_complex "split[a][b];[a]palettegen=max_colors=256:reserve_transparent=0:stats_mode=single[p];[b][p]paletteuse=new=1:dither=none" -loop 0 game.gif

The current texture has a centered, continuous blue band and a red star on
the yellow upper hemisphere. Reimport after rebaking to refresh Godot's
cached asset. The headless suite also checks stripe placement and continuity.

Tutorial: usdRig/docs/concepts/tutorial-godot-baked-rig.md
Format: usdRig/docs/specs/rigexec-presentation.md

## Brain scenes

Two scenes run usdCharBehaviors brains through `RigExecBrain`. Both need the
extension built with `RIGEXEC_GODOT_WITH_BRAIN` (see the addon README). The
assets they play are checked in, baked at rigExec format 77 against usdRig
590ed15 and compiled with `brainc` at usdCharBehaviors f822fa0:

- `brain_ball.tscn` (WASD or left stick to roll, E to spin, Space to hop,
  R to reset) plays `rolling_ball.rigexec` (`python demo/setup_rolling.py
  --build`, presentation included) and `ball_controller.brainexec`:

      brainc examples/ball/ball_controller.usda --rigexec rolling_ball.rigexec -o ball_controller.brainexec

  compiled against the same `rolling_ball.rigexec` this scene plays,
  because `RigExecBrain.start()` checks the brain's rig pin against the
  player's character. Rebake one and you recompile the other.
  Rolled into a wall or crate, the body stops at the collider and the
  brain sees it in the velocity the scene pushes back: it fires `Bumped`
  and squashes the ball against the wall for 0.3 s.
- `town.tscn` (+/- to change the clock speed, 1 to 5 to jump to the well,
  market, smithy, tavern or home hour) plays `biped.rigexec`, usdRig's
  `examples/biped/Biped.usda` baked with a presentation, and
  `town_npc.brainexec`:

      python tools/export_biped_assets.py <usdRig> biped.rexp
      rigExecBake <usdRig>/examples/biped/Biped.usda --presentation biped.rexp -o biped.rigexec
      brainc examples/town/town_npc.usda --rigexec biped.rigexec -o town_npc.brainexec

  `export_biped_assets.py` (needs USD, numpy and OpenSubdiv; it builds
  `tools/biped_limit.cpp` on first use) writes one presentation mesh per
  material subset of the biped's body, read through limit stencils so Godot
  shows the subdivided surface the rig deforms, plus the public controls
  the brain drives (Main, M_Body, M_Chest, M_Head, the leg IKs and both
  arms). The scene builds a small town with a navigation mesh and marks
  each errand's door with a node in the group the NPC's `navQuery` sensors
  ask for. Without a presentation it falls back to drawing the joints.

`brain_breakdown.gd` is an overlay that reads a running `RigExecBrain`,
labelled by the usdBrain OpenUSD prim types behind each part: intents pushed
(BrainIntentChannel), active states (BrainStateMachine), chosen slot
properties of the BrainBlackboard, capsule velocity (BrainLocomotion) and
recent events (BrainEvent). `record_brain_ball.gd` and `record_town.gd`
drive each scene with scripted input and that overlay for a capture; the
ball's ends with two wall hits shown at quarter speed (`Engine.time_scale`):

    godot --path demo --write-movie ball.avi --fixed-fps 30 --script record_brain_ball.gd
    godot --path demo --write-movie town.avi --fixed-fps 30 --script record_town.gd
