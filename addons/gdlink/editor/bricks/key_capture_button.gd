@tool
extends Button

signal key_captured(key_name)

func _ready():
	set_process_input(false)
	toggled.connect(_on_toggled)

func _on_toggled(pressed):
	set_process_input(pressed)
	set_process_unhandled_key_input(pressed)
	text = "Waiting..." if pressed else "Press..."
	if pressed:
		grab_click_focus()
		grab_focus()

func _input(event):
	if not button_pressed:
		return

	if event is InputEventKey and event.pressed:
		var key_code = event.keycode
		var key_label = OS.get_keycode_string(key_code)

		# Readable names for keys whose keycode string is not what a user expects.
		if key_code == KEY_SPACE: key_label = "Space"
		elif key_code == KEY_ENTER: key_label = "Enter"
		elif key_code == KEY_ESCAPE: key_label = "Escape"
		elif key_code == KEY_BACKSPACE: key_label = "BackSpace"
		elif key_code == KEY_TAB: key_label = "Tab"
		elif key_code == KEY_SHIFT: key_label = "Shift"
		elif key_code == KEY_CTRL: key_label = "Ctrl"
		elif key_code == KEY_ALT: key_label = "Alt"
		elif key_code == KEY_UP: key_label = "Up"
		elif key_code == KEY_DOWN: key_label = "Down"
		elif key_code == KEY_LEFT: key_label = "Left"
		elif key_code == KEY_RIGHT: key_label = "Right"

		key_captured.emit(key_label)
		button_pressed = false
		set_process_input(false)
		text = "Press..."
		accept_event()
