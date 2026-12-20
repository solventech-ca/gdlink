#ifndef GDLINK_VALUE_PARSE_H
#define GDLINK_VALUE_PARSE_H

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {

/**
 * Turning text into values (save files, variable values, literals typed in a brick field).
 *
 * Godot's str_to_var also builds objects: "Object(Node, ...)" instantiates a class, and a "script" property set to
 * Resource("...") loads and runs that script. Text a player can edit (a save file, a value typed into the game) must
 * never reach it with those constructors, so every parse in GDLink goes through here:
 *
 *   parse(text, ok)      plain values only (numbers, strings, vectors, colours, arrays, dictionaries, ...).
 *                        Text that names an object constructor (Object / Resource / SubResource / ExtResource) is
 *                        refused: ok = false and the result is NIL. Otherwise ok reports whether str_to_var produced a
 *                        value (NIL only for "null").
 *   array_literal(text)  "[1, 2, 3]" in Godot or JSON syntax; an empty Array when the text is not an array.
 */
namespace ValueParse {

bool names_object(const String &p_text);
Variant parse(const String &p_text, bool &r_ok);
Array array_literal(const String &p_text);

} // namespace ValueParse

} // namespace godot

#endif // GDLINK_VALUE_PARSE_H
