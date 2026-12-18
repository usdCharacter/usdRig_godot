# usdRig_godot — rigExec runtime plugin for Godot 4.7+

Play back `.rigexec` files — baked usdRig characters — in Godot with no USD
anywhere. A `.rigexec` file is a static exec graph whose inputs Godot drives;
it holds no animation. The GDExtension compiles the zero-USD
`rigExecRuntime` straight from the usdRig sources, so for the same input
values the results are bit-identical to the baked path there.

- Addon: `addons/rigexec` (see its README for install, use, and mapping)
- Demo game: `demo` ("Roll / Collect" — open `demo/project.godot` in
  Godot 4.7+ and press F5)
- Dev plan: `PLAN.md`

## Install

Download `rigexec-addon.zip` from the latest `godot-addon` workflow run
(Actions tab) or release, unzip it into a Godot project so the folder lands
at `res://addons/rigexec`, then run the project once. The `.gdextension`
loads automatically, no enable step; the editor import plugin turns a
`.rigexec` file into a `RigExecCharacter` resource on import.

## Build from source

The extension builds with CMake against two installed USD-free SDKs: the
rigExec SDK from usdRig (590ed15: `.rigexec` format 77, op registry ABI 16)
and the usdBrain package from usdCharBehaviors built against it.
`.github/workflows/build.yml` pins both and shows the full commands; in
short:

```sh
git clone --recurse-submodules https://github.com/usdCharacter/usdRig_godot.git
cmake -S usdRig -B usdRig-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=$PWD/sdk/rigexec -DRIGEXEC_WITH_USD=OFF \
      -DRIGEXEC_BUILD_TESTS=OFF -DRIGEXEC_BUILD_PYTHON=OFF \
      -DRIGEXEC_BUILD_OVRIG=OFF -DRIGEXEC_WITH_VULKAN=OFF
cmake --build usdRig-build && cmake --install usdRig-build
cmake -S usdCharBehaviors -B usdBrain-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=$PWD/sdk/usdbrain -DCMAKE_PREFIX_PATH=$PWD/sdk/rigexec \
      -DUSDBRAIN_WITH_RIGEXEC=ON -DUSDBRAIN_BUILD_TESTS=OFF -DUSDBRAIN_BUILD_SCHEMAS=OFF
cmake --build usdBrain-build && cmake --install usdBrain-build
cmake -S usdRig_godot -B godot-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$PWD/sdk/rigexec;$PWD/sdk/usdbrain" \
      -DGODOTCPP_TARGET=template_debug
cmake --build godot-build
```

The library and the two shared rigExec libraries it loads land in
`addons/rigexec/bin`. Pass `-DRIGEXEC_GODOT_WITH_BRAIN=OFF` to build the
player alone (no usdBrain package needed). On macOS add
`-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to all three configures for a
universal library. `thirdparty/godot-cpp` is a submodule pinned to master
@ `507ed9d`. The older `SConstruct` compiles the runtime from sibling
sources and no longer matches usdRig's layout; it is kept only for
reference.

## Demo

The demo ships pre-baked (`.rigexec` assets, goldens) so it runs without a
USD build — but it needs the compiled extension first. After building:

- Windows: `demo\setup_demo.bat` (copies the addon in, bakes `fk.rigexec`
  and `fk_1002.rigexec`)
- Linux/macOS: `demo/setup_demo.sh`

then open `demo/project.godot` and play. See `demo/README.md` for controls,
the rolling-ball rebuild (`python demo/setup_rolling.py --build`), and
headless verification. `demo/addons` is a local copy made by setup, never
committed.

## CI

`.github/workflows/build.yml` builds the extension on Windows, Linux, and
macOS (debug + release), runs the no-USD-imports gate on every library, and
assembles `rigexec-addon.zip`. It checks out this repo plus a sibling
`usdRig` taken from the `USDRIG_REPO` / `USDRIG_REF` repository variables.
Push a `v*` tag (`git tag v1.0.0 && git push origin v1.0.0`) to publish the
zip as an asset on a GitHub release for that tag.

## License

MIT — see `LICENSE`. The built libraries also compile in third-party code
under its own terms; see `addons/rigexec/THIRD_PARTY_NOTICES.md`.
