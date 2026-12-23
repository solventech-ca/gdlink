# Changelog

All notable changes to GDLink. Versions follow `X.Y` for a release line's first version and `X.Y.Z` for fixes.

## 2.0.1

- Motion3D and Motion2D: Character moves, forces and torques now cover the whole logic tick. When GDLink's logic
  rate differed from Godot's physics rate (for example the default 60 Hz logic with 120 Hz physics) characters moved
  and rigid bodies were pushed at the wrong strength (half at 60/120, double at 120/60). Projects running both at the
  same rate (Godot's default) are unchanged. Surface-gravity crawling turns over the same tick time. Characters on a
  moving platform are carried exactly as far as the platform moves, also when it turns or changes speed, and keep its
  speed when they leave it. The body's own Platform Floor Layers, Wall Layers and On Leave settings decide, as in Godot.
- Moving platforms: a character now stays where it stands on a platform moved by Path or by Motion's Simple Move. On a
  Simple Move platform the speed counted twice and threw the character forward; on a body below a moved parent it was
  not carried at all; and with logic at half the physics rate it slid off a Path platform. Simple Move no longer sets the
  platform's constant velocity, and switches Sync to Physics off on the bodies it moves, as Path does. Both leave Top Level
  children alone.
- Radar: new **Mask** (collision layers; also used for line of sight), **Max** (colliders checked per tick, default
  64) and **Signed** (angle output negative to the right, positive to the left) settings. Defaults keep 2.0 behaviour.
  The host's own body no longer uses up a result. When nothing is detected, the distance output now reports the
  radar's range instead of 0, so "closer than X" checks no longer fire on an empty radar.
- Track To, Edit Object (Track To turn rate), Path, Servo, SpringArm3D smoothing, Mouse (gamepad look) and the
  Movement listener: per-second rates now use the logic tick they run on. With logic and physics at different rates
  they ran at the wrong speed (half at 60/120), and the Movement listener read speeds from the physics step. Projects
  running both at the same rate are unchanged.
- ProcMo: Reel, Glide and swinging on the web line use the logic tick too. With logic slower than physics a held swing
  was also taken for a new push on every tick, so it never ended, and Reel let a hanging body down at a quarter of its
  speed.
- Editor: opening or undoing a large graph now batches State visibility and layout updates, so the editor spends less
  time laying out the same graph repeatedly. Collapsing bricks before saving can further reduce the time needed to open large graphs.

## 2.0

First open-source release, under the MIT licence. No editions, keys or activation; neither the editor addon nor
games made with it make network connections.

- Native C++ runtime (GDExtension) for every brick; graphs are saved as plain data in the scene.
- 74 bricks: listeners, gates (AND, OR, NAND, NOR, XOR, state, GDScript) and executors for 2D and 3D motion, physics,
  animation, audio, UI, cameras, variables, scenes, messages and shaders.
- States and global bricks (one chain shared by several states), local and global variables, presets, copy and
  paste between projects, and a visual debugger that shows pulses flowing through the graph while the game runs.
- Web export with and without threads from Windows and Linux editors.

History before 2.0 (the closed 1.x product) is not part of this repository. Graphs made with 1.x do not open in 2.0.
