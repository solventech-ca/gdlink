# Changelog

All notable changes to GDLink. Versions follow `X.Y` for a release line's first version and `X.Y.Z` for fixes.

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
