extends RefCounted
## Security-test payload: if anything ever instantiates this script from text, the marker below is set.

func _init() -> void:
	Engine.set_meta("gdlink_parse_payload_ran", true)
