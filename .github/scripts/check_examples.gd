extends SceneTree
## Exercise real GDLink graphs with simulated keys, including long holds at the edges.

var failed := false


func _initialize() -> void:
    run.call_deferred()


func check(ok: bool, message: String) -> void:
    if not ok:
        failed = true
        push_error(message)


func press(code: Key, down: bool) -> void:
    var event := InputEventKey.new()
    event.keycode = code
    event.physical_keycode = code
    event.pressed = down
    Input.parse_input_event(event)


func wait_ticks(count: int) -> void:
    for tick in count:
        await physics_frame


func hold(code: Key, ticks: int = 6) -> void:
    press(code, true)
    await wait_ticks(ticks)
    press(code, false)
    await wait_ticks(3)


func test_movement(player: Node2D, lesson: String) -> void:
    var start := player.position
    await hold(KEY_D, 24)
    if lesson == "practice/FindTheBug":
        check(player.position == start, "The debug exercise should start at zero speed")
        return
    var stopped := player.position
    var speed: float = {"01_FirstMove": 300.0, "03_WASD": 220.0}.get(lesson, 180.0)
    var expected := speed * 24.0 / Engine.physics_ticks_per_second
    check(absf(stopped.x - start.x - expected) < 6.0, lesson + " moved at the wrong speed")
    await wait_ticks(15)
    check(player.position.is_equal_approx(stopped), lesson + " drifted after release")
    await hold(KEY_D, Engine.physics_ticks_per_second * 6)
    check(player.position.x > 840 and player.position.x <= 888, lesson + " missed the edge")
    await hold(KEY_R)
    check(player.position.is_equal_approx(start), lesson + " did not reset")
    if lesson == "03_WASD":
        for code in [KEY_A, KEY_W, KEY_S]:
            await hold(code, Engine.physics_ticks_per_second * 5)
            var pos := player.position
            check(Rect2(72, 184, 817, 243).has_point(pos), "Player left the field")
            var direction: Vector2 = {KEY_A: Vector2.LEFT, KEY_W: Vector2.UP, KEY_S: Vector2.DOWN}[code]
            check((pos - start).dot(direction) > 80, "Wrong direction for " + OS.get_keycode_string(code))
            await hold(KEY_R)
        press(KEY_A, true)
        press(KEY_D, true)
        await wait_ticks(16)
        check(player.position.is_equal_approx(start), "Opposite keys did not cancel")
        press(KEY_A, false)
        press(KEY_D, false)


func run() -> void:
    for lesson in [
        "01_FirstMove", "02_HelpPanel", "03_WASD", "04_ScoreCounter",
        "05_PresetMove", "06_DebugMove", "practice/FindTheBug"
    ]:
        print("Testing ", lesson)
        var scene: Node = load("res://examples/" + lesson + ".tscn").instantiate()
        root.add_child(scene)
        current_scene = scene
        await wait_ticks(10)
        for label in ["Heading", "Controls", "Inspect", "Experiment", "Graph"]:
            var caption := scene.get_node(label) as Label
            check(Rect2(0, 0, 960, 600).encloses(caption.get_rect()), lesson + " clips " + label)
        match lesson:
            "02_HelpPanel":
                var panel := scene.get_node("HelpPanel") as Control
                check(panel.visible, "Help must start visible")
                await hold(KEY_H)
                check(not panel.visible, "H did not hide help")
                await hold(KEY_S)
                check(panel.visible, "S did not restore help")
            "04_ScoreCounter":
                var score := scene.get_node("Score") as Label
                check(score.text == "Score: 0", "Incorrect initial score")
                await hold(KEY_SPACE, Engine.physics_ticks_per_second)
                check(score.text == "Score: 1", "Holding Space should score once")
                await hold(KEY_SPACE)
                check(score.text == "Score: 2", "Second press should score again")
            _:
                await test_movement(scene.get_node("PlayerIcon"), lesson)
        scene.queue_free()
        await process_frame
    if not failed:
        print("PASS: tutorial controls and bounds")
    quit(1 if failed else 0)
