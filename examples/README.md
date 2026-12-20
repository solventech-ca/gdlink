# GDLink starter lessons

Enable **GDLink** in **Project Settings → Plugins**. Open a numbered scene, select the node listed below and open the **GDLink** panel. Press **F6** to play the current scene. Click the game window so it receives your keys. Press **F8** to stop and edit the graph.

In the repository project, **F5** always starts First Move. When adding these examples to another project, keep the whole `examples/` directory at `res://examples/`, including `shared/`. The scenes use a 960 × 600 play area.

| Scene | Select | Try it | Website lesson |
| --- | --- | --- | --- |
| [01 First Move](01_FirstMove.tscn) | PlayerIcon | Hold D, release to stop, then press R to reset. | [First graph](https://gdlink.solventech.ca/learn/first-move.html) |
| [02 Help Panel](02_HelpPanel.tscn) | HelpPanel | Press H to hide the panel and S to show it. | [Visibility](https://gdlink.solventech.ca/learn/help-panel.html) |
| [03 WASD](03_WASD.tscn) | PlayerIcon | Hold two directions together. Opposite keys cancel. | [Four directions](https://gdlink.solventech.ca/learn/wasd.html) |
| [04 Score Counter](04_ScoreCounter.tscn) | Score | Hold Space for one point. Release and press again for two. | [Local variables](https://gdlink.solventech.ca/learn/score-counter.html) |
| [05 Preset Move](05_PresetMove.tscn) | PlayerIcon | Compare Speed 180 with 300 in lesson 01. | [Presets](https://gdlink.solventech.ca/learn/presets.html) |
| [06 Debug Move](06_DebugMove.tscn) | PlayerIcon | Turn on Visual Debug and follow the active wires while holding D. | [Visual Debug](https://gdlink.solventech.ca/learn/visual-debug.html) |

## Build the movement graph

1. Open **01 First Move** and save a copy. Select **PlayerIcon**. In the GDLink panel, remove its three bricks to start from an empty graph. Leave the **Main** graph in place so R still resets the player.
2. Add a **Keyboard** listener. Set Key to **D** and Trigger to **While Held**.
3. Connect **Keyboard → AND → Motion2D**. Set Physics Mode to **Character**, Mode to **Top-Down**, X to **1**, Y to **0**, Speed to **300** and Local to **Off**. Save and press **F6**.
4. To try the preset, clear that graph again and insert **Hold D - Move Right**. Apply the same Character and Top-Down settings and change Speed to **180**. Compare with lesson 05.

The web lessons use a Sprite2D and Simple motion. These scenes put the sprite inside a CharacterBody2D so the field edges stop it. The movement graph belongs on **PlayerIcon**, one level above **Icon**. The **Main** graph handles R separately. All gameplay uses GDLink bricks.

## Find the bug

Open [practice/FindTheBug.tscn](practice/FindTheBug.tscn), select **PlayerIcon**, turn on Visual Debug and press **F6**. Hold D. Can you see where the signal goes? Compare the final brick with lesson 06. Stop the game, change one setting and run it again.
