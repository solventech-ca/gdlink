@tool
extends GraphNode

## One brick in the editor graph: the GraphNode the user sees, carrying the brick's editor record as typed fields.
## (Before 2.0.0-beta1 these lived in GraphNode metadata under string keys.) BrickFactory creates every BrickNode and
## sets every field; the saved form is built from them by BrickFactory.serialize_brick and the native editor graph.
## Property controls inside the brick still carry their own small metadata (property_name and the like).

var category: String = ""            # Listener, Gate or Executor
var brick_type: String = ""          # the brick's display type (for a Gate, the selected gate type such as NAND)
var properties: Dictionary = {}      # property values, keyed by property name (state_mask included)
var brick_name: String = ""          # the user's label for the brick (shown in the title)
var enabled: bool = true
var expanded: bool = false           # property rows shown (false: collapsed to the title)
var user_hidden: bool = false        # hidden by the user (Hide Selected), independent of the State filter
var brick_color = null               # Color chosen by the user, or null for the category's style
var dimension: String = ""           # "2D" or "3D" context the brick was made for
var debug_verbose: bool = false      # the brick's debug toggle
var required_width: float = 0.0      # the width the editor holds the brick at (by category)
var controls_built: bool = false     # property rows built (a collapsed brick builds them on first expand)
var controls_ready: bool = false     # property rows built and wired
var lazy_property_config: Dictionary = {}  # the brick config used to build the rows on first expand
var saved_size: Vector2 = Vector2.ZERO     # size kept while collapsed by "collapse all", restored on expand
# Global brick group ({"group", "member", "all"}), {} when not Global (states/global_bricks.gd)
var global_group: Dictionary = {}


## The brick's record as the native editor graph reads it (GDLinkEditorGraph.snapshot_brick's metas).
func record() -> Dictionary:
	return {"category": category, "brick_type": brick_type, "properties": properties, "brick_name": brick_name,
		"enabled": enabled, "expanded": expanded, "user_hidden": user_hidden, "brick_color": brick_color,
		"debug_verbose": debug_verbose, "dimension": dimension, "global": global_group}
