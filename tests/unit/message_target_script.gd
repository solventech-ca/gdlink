extends Node

func on_message(subject, body, sender):
	set_meta("received_subject", subject)
	set_meta("received_body", body)
