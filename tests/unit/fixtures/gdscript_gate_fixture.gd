extends RefCounted
## Project script for the GDScript gate tests: evaluate() passes, is_closed() does not.

func evaluate() -> bool:
	return true


func is_closed() -> bool:
	return false
