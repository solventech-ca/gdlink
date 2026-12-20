@tool
extends RefCounted

## Builds the local dialog's timer and narration controls and handles their signals.
const LimitSpinFactory = preload("res://addons/gdlink/editor/variables/limit_spin_factory.gd")
const LocalVariablesManagerClass = preload("res://addons/gdlink/editor/variables/local_variables_manager.gd")

func build_timer_input(timer_value: Dictionary = {}) -> VBoxContainer:
	var normalized: Dictionary = LocalVariablesManagerClass.normalize_timer_value(timer_value)
	var box := VBoxContainer.new()
	box.name = "TimerInput"
	box.add_theme_constant_override("separation", 4)

	var mode_row := HBoxContainer.new()
	mode_row.name = "ModeRow"
	var mode_label := Label.new()
	mode_label.text = "Mode:"
	mode_label.custom_minimum_size = Vector2(70, 0)
	mode_row.add_child(mode_label)
	var mode_option := OptionButton.new()
	mode_option.name = "TimerMode"
	mode_option.add_item("Count Up")
	mode_option.add_item("Count Down")
	mode_option.select(1 if normalized.get("mode", "Count Up") == "Count Down" else 0)
	mode_option.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	mode_row.add_child(mode_option)
	box.add_child(mode_row)

	var format_row := HBoxContainer.new()
	format_row.name = "FormatRow"
	var format_label := Label.new()
	format_label.text = "Format:"
	format_label.custom_minimum_size = Vector2(70, 0)
	format_row.add_child(format_label)
	var format_option := OptionButton.new()
	format_option.name = "TimerFormat"
	for option in ["Raw Milliseconds", "Seconds", "MM:SS", "MM:SS.mmm", "HH:MM:SS"]:
		format_option.add_item(option)
	var selected_format := str(normalized.get("format", "MM:SS"))
	for i in range(format_option.item_count):
		if format_option.get_item_text(i) == selected_format:
			format_option.select(i)
			break
	format_option.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	format_row.add_child(format_option)
	box.add_child(format_row)

	var duration_row := HBoxContainer.new()
	duration_row.name = "DurationRow"
	var duration_label := Label.new()
	duration_label.text = "Duration:"
	duration_label.custom_minimum_size = Vector2(70, 0)
	duration_row.add_child(duration_label)
	var duration_spin = LimitSpinFactory.create_compact()
	duration_spin.name = "TimerDuration"
	duration_spin.min_value = 0.0
	duration_spin.max_value = 36000.0
	duration_spin.step = 0.1
	duration_spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	duration_spin.value = float(normalized.get("duration_seconds", 10.0))
	duration_row.add_child(duration_spin)
	duration_row.visible = normalized.get("mode", "Count Up") == "Count Down"
	mode_option.item_selected.connect(func(index: int):
		duration_row.visible = index == 1
	)
	box.add_child(duration_row)

	var elapsed_row := HBoxContainer.new()
	elapsed_row.name = "TimerElapsedRow"
	var elapsed_label := Label.new()
	elapsed_label.text = "Elapsed:"
	elapsed_label.custom_minimum_size = Vector2(70, 0)
	elapsed_row.add_child(elapsed_label)
	var elapsed_spin = LimitSpinFactory.create_compact()
	elapsed_spin.name = "TimerElapsed"
	elapsed_spin.min_value = 0.0
	elapsed_spin.max_value = 36000.0
	elapsed_spin.step = 0.1
	elapsed_spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	elapsed_spin.value = float(normalized.get("elapsed_seconds", 0.0))
	elapsed_row.add_child(elapsed_spin)
	box.add_child(elapsed_row)

	var state_row := HBoxContainer.new()
	state_row.name = "TimerStateRow"
	var running_check := CheckBox.new()
	running_check.name = "TimerRunning"
	running_check.text = "Running"
	running_check.button_pressed = bool(normalized.get("running", false))
	state_row.add_child(running_check)
	var paused_check := CheckBox.new()
	paused_check.name = "TimerPaused"
	paused_check.text = "Paused"
	paused_check.button_pressed = bool(normalized.get("paused", false))
	state_row.add_child(paused_check)
	box.add_child(state_row)

	return box

func build_narration_input() -> VBoxContainer:
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	# BBCode toolbar
	var toolbar := HBoxContainer.new()
	toolbar.name = "NarrationToolbar"
	var tag_buttons := {
		"B": ["[b]", "[/b]"],
		"I": ["[i]", "[/i]"],
		"U": ["[u]", "[/u]"],
		"Color": ["[color=yellow]", "[/color]"],
		"Size": ["[font_size=24]", "[/font_size]"]
	}
	for label_text in tag_buttons.keys():
		var tag_button := Button.new()
		tag_button.text = label_text
		tag_button.tooltip_text = "Insert %s BBCode tags" % label_text
		var tags: Array = tag_buttons[label_text]
		tag_button.pressed.connect(func(): _insert_narration_tag_local(box, tags[0], tags[1]))
		toolbar.add_child(tag_button)
	box.add_child(toolbar)

	var text_edit := TextEdit.new()
	text_edit.name = "NarrationEdit"
	text_edit.custom_minimum_size = Vector2(0, 120)
	text_edit.placeholder_text = "Hello {PlayerName}!\n[b]BBCode[/b] supported."
	text_edit.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	text_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	text_edit.text_changed.connect(func(): refresh_narration_preview(box))
	box.add_child(text_edit)

	var preview_label := Label.new()
	preview_label.text = "Preview:"
	preview_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	box.add_child(preview_label)

	var preview := RichTextLabel.new()
	preview.name = "NarrationPreview"
	preview.bbcode_enabled = true
	preview.fit_content = true
	preview.custom_minimum_size = Vector2(0, 48)
	preview.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.add_child(preview)
	return box

func _insert_narration_tag_local(container: VBoxContainer, open_tag: String, close_tag: String):
	var text_edit: TextEdit = container.get_node_or_null("NarrationEdit")
	if not text_edit:
		return
	if text_edit.has_selection():
		var selected = text_edit.get_selected_text()
		text_edit.insert_text_at_caret(open_tag + selected + close_tag)
	else:
		text_edit.insert_text_at_caret(open_tag + close_tag)
		# Move caret between the tags
		var caret_col = text_edit.get_caret_column()
		text_edit.set_caret_column(caret_col - close_tag.length())
	text_edit.grab_focus()
	refresh_narration_preview(container)

func refresh_narration_preview(container: VBoxContainer):
	var text_edit: TextEdit = container.get_node_or_null("NarrationEdit")
	var preview: RichTextLabel = container.get_node_or_null("NarrationPreview")
	if text_edit and preview:
		preview.text = text_edit.text

func build_narration_group_input() -> VBoxContainer:
	var box := VBoxContainer.new()
	box.name = "NarrationGroupBox"
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	var header := Label.new()
	header.text = "Narration Group (dialog lines, played in order)"
	header.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7))
	box.add_child(header)

	var rows_holder := VBoxContainer.new()
	rows_holder.name = "RowsHolder"
	rows_holder.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.add_child(rows_holder)

	var add_btn := Button.new()
	add_btn.text = "+ Add Line"
	add_btn.tooltip_text = "Append a new narration line to this group"
	add_btn.pressed.connect(func(): _add_narration_group_line(rows_holder, ""))
	box.add_child(add_btn)

	# Seed with one empty line for new groups.
	_add_narration_group_line(rows_holder, "")
	return box

func _add_narration_group_line(rows_holder: VBoxContainer, text: String):
	# Outer container: VBox (header row + BBCode toolbar + preview row)
	var row_box := VBoxContainer.new()
	row_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	# --- Header row: drag handle | idx | TextEdit | preview | up | down | remove ---
	var header_row := HBoxContainer.new()
	header_row.name = "HeaderRow"
	header_row.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	var drag_handle := Button.new()
	drag_handle.name = "DragHandle"
	drag_handle.text = "::"
	drag_handle.tooltip_text = "Drag to reorder"
	drag_handle.custom_minimum_size = Vector2(26, 0)
	drag_handle.flat = true
	header_row.add_child(drag_handle)

	var idx_label := Label.new()
	idx_label.name = "IdxLabel"
	idx_label.custom_minimum_size = Vector2(26, 0)
	idx_label.add_theme_color_override("font_color", Color(0.5, 0.7, 0.9))
	header_row.add_child(idx_label)

	var text_edit := TextEdit.new()
	text_edit.name = "LineEdit"
	text_edit.custom_minimum_size = Vector2(0, 52)
	text_edit.placeholder_text = "Hello {PlayerName}!  [b]BBCode[/b] supported."
	text_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	text_edit.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
	text_edit.text = text
	header_row.add_child(text_edit)

	var preview_toggle := Button.new()
	preview_toggle.name = "PreviewToggle"
	preview_toggle.text = "Preview"
	preview_toggle.tooltip_text = "Toggle rendered BBCode preview"
	preview_toggle.toggle_mode = true
	preview_toggle.flat = true
	preview_toggle.custom_minimum_size = Vector2(64, 0)
	header_row.add_child(preview_toggle)

	var up_btn := Button.new()
	up_btn.text = "^"
	up_btn.tooltip_text = "Move line up"
	up_btn.flat = true
	up_btn.pressed.connect(func(): _move_narration_group_row(rows_holder, row_box, -1))
	header_row.add_child(up_btn)

	var down_btn := Button.new()
	down_btn.text = "v"
	down_btn.tooltip_text = "Move line down"
	down_btn.flat = true
	down_btn.pressed.connect(func(): _move_narration_group_row(rows_holder, row_box, 1))
	header_row.add_child(down_btn)

	var rm_btn := Button.new()
	rm_btn.text = "x"
	rm_btn.tooltip_text = "Remove this line"
	rm_btn.flat = true
	rm_btn.pressed.connect(func(): _remove_narration_group_row(rows_holder, row_box))
	header_row.add_child(rm_btn)

	row_box.add_child(header_row)

	# --- BBCode mini toolbar: [B] [I] [U] [Color] ---
	var bb_toolbar := HBoxContainer.new()
	bb_toolbar.name = "BBToolbar"
	var bbcode_tags := [["B", "[b]", "[/b]", "Bold"], ["I", "[i]", "[/i]", "Italic"],
		["U", "[u]", "[/u]", "Underline"], ["Color", "[color=yellow]", "[/color]", "Yellow color"]]
	for tag_info in bbcode_tags:
		var btn := Button.new()
		btn.text = tag_info[0]
		btn.tooltip_text = tag_info[3]
		btn.flat = true
		btn.custom_minimum_size = Vector2(32, 0)
		var open_tag: String = tag_info[1]
		var close_tag: String = tag_info[2]
		btn.pressed.connect(func(): _insert_tag_in_text_edit(text_edit, open_tag, close_tag))
		bb_toolbar.add_child(btn)
	row_box.add_child(bb_toolbar)

	# --- BBCode preview (hidden by default, toggled by Preview) ---
	var preview := RichTextLabel.new()
	preview.name = "RowPreview"
	preview.bbcode_enabled = true
	preview.fit_content = true
	preview.visible = false
	preview.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	preview.add_theme_color_override("default_color", Color(0.85, 0.85, 0.85))
	row_box.add_child(preview)

	# Wire preview toggle
	preview_toggle.toggled.connect(func(on: bool):
		preview.visible = on
		if on:
			preview.text = text_edit.text
	)
	text_edit.text_changed.connect(func():
		if preview.visible:
			preview.text = text_edit.text
	)

	# Wire drag-and-drop reorder via set_drag_forwarding
	drag_handle.set_drag_forwarding(
		func(_pos: Vector2) -> Variant: return row_box,
		func(_pos: Vector2, data: Variant) -> bool:
			return data is VBoxContainer and data != row_box and is_instance_valid(data) and data.get_parent() == rows_holder,
		func(_pos: Vector2, data: Variant) -> void:
			if data is VBoxContainer and data != row_box:
				rows_holder.move_child(data, row_box.get_index())
				_renumber_narration_group_rows(rows_holder)
	)
	# Allow each row to accept drops from other rows
	row_box.set_drag_forwarding(
		func(_pos: Vector2) -> Variant: return null,
		func(_pos: Vector2, data: Variant) -> bool:
			return data is VBoxContainer and data != row_box and is_instance_valid(data) and data.get_parent() == rows_holder,
		func(_pos: Vector2, data: Variant) -> void:
			if data is VBoxContainer and data != row_box:
				rows_holder.move_child(data, row_box.get_index())
				_renumber_narration_group_rows(rows_holder)
	)

	# Add a visual separator between rows
	var sep := HSeparator.new()
	sep.modulate = Color(0.3, 0.3, 0.3, 0.6)
	row_box.add_child(sep)

	rows_holder.add_child(row_box)
	_renumber_narration_group_rows(rows_holder)

func _insert_tag_in_text_edit(text_edit: TextEdit, open_tag: String, close_tag: String) -> void:
	if not is_instance_valid(text_edit):
		return
	var sel := text_edit.get_selected_text()
	if sel.is_empty():
		var caret_col := text_edit.get_caret_column()
		var caret_line := text_edit.get_caret_line()
		text_edit.insert_text_at_caret(open_tag + close_tag)
		# Place caret between tags
		text_edit.set_caret_column(caret_col + open_tag.length(), true, caret_line)
	else:
		text_edit.insert_text_at_caret(open_tag + sel + close_tag)

func _remove_narration_group_row(rows_holder: VBoxContainer, row_box: VBoxContainer):
	if rows_holder.get_child_count() <= 1:
		# Always keep one row so the user has somewhere to type
		var header: HBoxContainer = row_box.get_node_or_null("HeaderRow")
		if header:
			var first_edit: TextEdit = header.get_node_or_null("LineEdit")
			if first_edit:
				first_edit.text = ""
		return
	row_box.queue_free()
	# Renumber on next frame after queue_free settles.
	call_deferred("_renumber_narration_group_rows", rows_holder)

func _move_narration_group_row(rows_holder: VBoxContainer, row_box: VBoxContainer, delta: int):
	var current_index := row_box.get_index()
	var new_index := current_index + delta
	if new_index < 0 or new_index >= rows_holder.get_child_count():
		return
	rows_holder.move_child(row_box, new_index)
	_renumber_narration_group_rows(rows_holder)

func _renumber_narration_group_rows(rows_holder: VBoxContainer):
	for i in range(rows_holder.get_child_count()):
		var row_box := rows_holder.get_child(i)
		var header: HBoxContainer = row_box.get_node_or_null("HeaderRow") if row_box else null
		if header:
			var idx_lbl: Label = header.get_node_or_null("IdxLabel")
			if idx_lbl:
				idx_lbl.text = "%d." % (i + 1)

func load_narration_group_lines(box: VBoxContainer, lines: Array):
	var rows_holder: VBoxContainer = box.get_node_or_null("RowsHolder")
	if not rows_holder:
		return
	for child in rows_holder.get_children():
		child.queue_free()
	if lines.is_empty():
		_add_narration_group_line(rows_holder, "")
		return
	for line in lines:
		_add_narration_group_line(rows_holder, str(line))

func collect_narration_group_lines(box: VBoxContainer) -> Array:
	var rows_holder: VBoxContainer = box.get_node_or_null("RowsHolder")
	var out: Array = []
	if not rows_holder:
		return out
	for row_box in rows_holder.get_children():
		var header: HBoxContainer = row_box.get_node_or_null("HeaderRow") if row_box else null
		if header:
			var line_edit: TextEdit = header.get_node_or_null("LineEdit")
			if line_edit:
				out.append(line_edit.text)
	return out
