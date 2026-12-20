/**
 * CursorExecutor
 */

#include "cursor_executor.h"
#include "../core/brick_schema.h"
#include "../core/path_policy.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(CursorExecutor) {
    s.id("cursor_executor")
            .name("Cursor")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(308)
            .icon("ToolSelect");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_tooltip("Changes the game's cursor graphic, visibility, confinement, capture, or cursor animation.");
    s.prop_option(
             "mode", "Set Cursor", { "Set Cursor", "Reset Cursor", "Set Visibility", "Set Behavior", "Animate Cursor" })
            .label("Mode")
            .tooltip("Cursor operation to execute.");
    s.prop_bool("visible", true)
            .label("Visible")
            .tooltip("Show/hide cursor for Set Visibility and Set Behavior.")
            .visible_if("mode", gdl_array({ "Set Visibility", "Set Behavior" }));
    s.prop_option("behavior", "Default", { "Default", "Screen Locked", "Center Locked" })
            .label("Behavior")
            .tooltip("Default, confined to window, or captured to center.")
            .visible_if("mode", "Set Behavior");
    s.prop_string("texture_path", "")
            .label("Texture")
            .tooltip("[Set Cursor] Texture2D resource path for the custom cursor.")
            .visible_if("mode", "Set Cursor");
    s.prop("hotspot", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Hotspot")
            .tooltip("Cursor hotspot in pixels.")
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }));
    s.prop_bool("flip_h", false)
            .label("Flip H")
            .tooltip("Flip cursor texture horizontally before rotation, scale, and offset.")
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }))
            .pack_group("cursor_flip");
    s.prop_bool("flip_v", false)
            .label("Flip V")
            .tooltip("Flip cursor texture vertically before rotation, scale, and offset.")
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }))
            .pack_group("cursor_flip");
    s.prop_float("cursor_scale", 1.0)
            .label("Scale")
            .tooltip("Uniform scale applied to the cursor texture before display. Hotspot scales with the texture.")
            .min(0.1)
            .max(8.0)
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }));
    s.prop("cursor_offset", "vector2", Variant(Vector2(0.0, 0.0)))
            .label("Offset")
            .tooltip(
                    "Pixel offset of the cursor visual relative to the click point. Negative X shifts the texture left, negative Y up.")
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }));
    s.prop_option("cursor_rotation", "None", { "None", "90 CW", "180", "90 CCW" })
            .label("Rotation")
            .tooltip("Rotate the cursor texture in 90 degree increments.")
            .visible_if("mode", gdl_array({ "Set Cursor", "Animate Cursor" }));
    s.prop_string("frame_1", "")
            .label("Frame 1")
            .tooltip("[Animate Cursor] Texture path for frame 1.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_2", "")
            .label("Frame 2")
            .tooltip("[Animate Cursor] Texture path for frame 2.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_3", "")
            .label("Frame 3")
            .tooltip("[Animate Cursor] Texture path for frame 3.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_4", "")
            .label("Frame 4")
            .tooltip("[Animate Cursor] Texture path for frame 4.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_5", "")
            .label("Frame 5")
            .tooltip("[Animate Cursor] Texture path for frame 5.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_6", "")
            .label("Frame 6")
            .tooltip("[Animate Cursor] Texture path for frame 6.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_7", "")
            .label("Frame 7")
            .tooltip("[Animate Cursor] Texture path for frame 7.")
            .visible_if("mode", "Animate Cursor");
    s.prop_string("frame_8", "")
            .label("Frame 8")
            .tooltip("[Animate Cursor] Texture path for frame 8.")
            .visible_if("mode", "Animate Cursor");
    s.prop_int("frame_count", 2)
            .label("Frames")
            .tooltip("[Animate Cursor] Number of authored frames to use.")
            .min(1)
            .max(8)
            .visible_if("mode", "Animate Cursor");
    s.prop_float("fps", 8.0)
            .label("FPS")
            .tooltip("[Animate Cursor] Animation frames per second.")
            .min(1.0)
            .max(60.0)
            .visible_if("mode", "Animate Cursor");
    s.prop_bool("loop", true)
            .label("Loop")
            .tooltip("[Animate Cursor] Loop frames.")
            .visible_if("mode", "Animate Cursor");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Native debug output; controlled by the ladybug header button.")
            .hidden();
}

namespace {

Input::MouseMode mode_from_behavior(const String &behavior, bool visible) {
    if (behavior == "Center Locked") { return Input::MOUSE_MODE_CAPTURED; }
    if (behavior == "Screen Locked") {
        return visible ? Input::MOUSE_MODE_CONFINED : Input::MOUSE_MODE_CONFINED_HIDDEN;
    }
    return visible ? Input::MOUSE_MODE_VISIBLE : Input::MOUSE_MODE_HIDDEN;
}

int32_t rotation_steps_from_label(const String &label) {
    if (label == "90 CW" || label == "90° CW" || label == "90 cw") return 1;
    if (label == "180" || label == "180°") return 2;
    if (label == "90 CCW" || label == "90° CCW" || label == "90 ccw" || label == "270" || label == "270°") return 3;
    return 0;
}

Ref<Texture2D> transform_cursor_texture(const Ref<Texture2D> &src, bool flip_h, bool flip_v, float scale,
        const Vector2 &offset, int32_t rotation_steps, Vector2 &hotspot) {
    if (src.is_null()) { return src; }
    bool no_op = !flip_h && !flip_v && Math::is_equal_approx(scale, 1.0f) && offset == Vector2() && rotation_steps == 0;
    if (no_op) { return src; }
    Ref<Image> img = src->get_image();
    if (img.is_null() || img->is_empty()) { return src; }
    img = img->duplicate();
    if (img->is_compressed()) { img->decompress(); }
    if (img->get_format() != Image::FORMAT_RGBA8) { img->convert(Image::FORMAT_RGBA8); }

    int32_t orig_w = img->get_width();
    int32_t orig_h = img->get_height();
    if (flip_h) {
        img->flip_x();
        hotspot.x = (float)(orig_w - 1) - hotspot.x;
    }
    if (flip_v) {
        img->flip_y();
        hotspot.y = (float)(orig_h - 1) - hotspot.y;
    }
    if (rotation_steps == 1) {
        img->rotate_90(CLOCKWISE);
        hotspot = Vector2((float)(orig_h - 1) - hotspot.y, hotspot.x);
    } else if (rotation_steps == 2) {
        img->rotate_180();
        hotspot = Vector2((float)(orig_w - 1) - hotspot.x, (float)(orig_h - 1) - hotspot.y);
    } else if (rotation_steps == 3) {
        img->rotate_90(COUNTERCLOCKWISE);
        hotspot = Vector2(hotspot.y, (float)(orig_w - 1) - hotspot.x);
    }

    if (!Math::is_equal_approx(scale, 1.0f)) {
        int32_t new_w = Math::max<int32_t>(1, (int32_t)Math::round((double)img->get_width() * (double)scale));
        int32_t new_h = Math::max<int32_t>(1, (int32_t)Math::round((double)img->get_height() * (double)scale));
        img->resize(new_w, new_h, Image::INTERPOLATE_BILINEAR);
        hotspot *= scale;
    }

    if (offset != Vector2()) {
        int32_t dx = (int32_t)Math::round(offset.x);
        int32_t dy = (int32_t)Math::round(offset.y);
        int32_t src_w = img->get_width();
        int32_t src_h = img->get_height();
        int32_t left_pad = Math::max<int32_t>(0, -dx);
        int32_t top_pad = Math::max<int32_t>(0, -dy);
        int32_t right_pad = Math::max<int32_t>(0, dx);
        int32_t bottom_pad = Math::max<int32_t>(0, dy);
        int32_t canvas_w = src_w + left_pad + right_pad;
        int32_t canvas_h = src_h + top_pad + bottom_pad;
        Ref<Image> canvas = Image::create_empty(canvas_w, canvas_h, false, Image::FORMAT_RGBA8);
        canvas->fill(Color(0, 0, 0, 0));
        canvas->blit_rect(img, Rect2i(0, 0, src_w, src_h), Vector2i(right_pad, bottom_pad));
        img = canvas;
        hotspot += Vector2((float)left_pad, (float)top_pad);
    }

    Ref<ImageTexture> tex = ImageTexture::create_from_image(img);
    return tex;
}

bool apply_cursor_texture(const String &texture_path, const Vector2 &hotspot, bool flip_h, bool flip_v, float scale,
        const Vector2 &offset, int32_t rotation_steps) {
    Input *input = Input::get_singleton();
    if (!input || texture_path.strip_edges().is_empty()) { return false; }
    Ref<Resource> res = GDLinkPathPolicy::load_resource(texture_path, "Cursor");
    Ref<Texture2D> tex = res;
    if (tex.is_null()) { return false; }
    Vector2 final_hotspot = hotspot;
    Ref<Texture2D> transformed =
            transform_cursor_texture(tex, flip_h, flip_v, scale, offset, rotation_steps, final_hotspot);
    if (transformed.is_null()) { transformed = tex; }
    input->set_custom_mouse_cursor(transformed, Input::CURSOR_ARROW, final_hotspot);
    return true;
}

void reset_cursor_texture() {
    Input *input = Input::get_singleton();
    if (!input) { return; }
    Ref<Resource> empty;
    input->set_custom_mouse_cursor(empty, Input::CURSOR_ARROW, Vector2());
}

void set_cursor_meta(Node *host, const String &mode, const String &path, int32_t frame_index = -1) {
    if (!host) { return; }
    host->set_meta("_gdlink_cursor_last_mode", mode);
    host->set_meta("_gdlink_cursor_last_texture", path);
    if (frame_index >= 0) { host->set_meta("_gdlink_cursor_last_frame_index", frame_index); }
}

PackedStringArray collect_frames(const Dictionary &props) {
    PackedStringArray frames;
    for (int32_t i = 1; i <= 8; i++) {
        String key = "frame_" + String::num_int64(i);
        String path = props.get(key, "").operator String().strip_edges();
        if (!path.is_empty()) { frames.push_back(path); }
    }
    int32_t frame_count = (int32_t)props.get("frame_count", frames.size()).operator int64_t();
    frame_count = Math::clamp(frame_count, 0, 8);
    while (frames.size() > frame_count) { frames.remove_at(frames.size() - 1); }
    return frames;
}

} // namespace

void CursorExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &CursorExecutor::execute);
}

CursorExecutor::CursorExecutor() { set_brick_type(TYPE_EXECUTOR); }

CursorExecutor::~CursorExecutor() {
    _animation_runtime_node = nullptr;
    _animation_host = nullptr;
}

void CursorExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Dictionary props = get_properties();
    String mode = props.get("mode", "Set Cursor").operator String();
    bool verbose = props.get("verbose", false).operator bool();
    String label = get_name().is_empty() ? String("cursor_executor") : String(get_name());
    Node *host = runtime_node->get_parent();
    Input *input = Input::get_singleton();
    Vector2 hotspot = props.get("hotspot", Vector2()).operator Vector2();
    bool flip_h = props.get("flip_h", false).operator bool();
    bool flip_v = props.get("flip_v", false).operator bool();
    float cursor_scale = (float)Math::clamp((double)props.get("cursor_scale", 1.0), 0.1, 8.0);
    Vector2 cursor_offset = props.get("cursor_offset", Vector2()).operator Vector2();
    int32_t rotation_steps = rotation_steps_from_label(props.get("cursor_rotation", "None").operator String());

    if (mode != "Animate Cursor") { _animation_active = false; }

    if (mode == "Set Cursor") {
        String texture_path = props.get("texture_path", "").operator String().strip_edges();
        bool ok = apply_cursor_texture(
                texture_path, hotspot, flip_h, flip_v, cursor_scale, cursor_offset, rotation_steps);
        set_cursor_meta(host, mode, ok ? texture_path : String());
        if (verbose) {
            UtilityFunctions::print(vformat(
                    "[Cursor] %s | Set Cursor | texture=%s hotspot=(%.1f,%.1f) flip_h=%s flip_v=%s scale=%.2f offset=(%.1f,%.1f) rot=%d ok=%s",
                    label, texture_path.is_empty() ? "<system>" : texture_path, hotspot.x, hotspot.y,
                    flip_h ? "true" : "false", flip_v ? "true" : "false", cursor_scale, cursor_offset.x,
                    cursor_offset.y, rotation_steps * 90, ok ? "true" : "false"));
        }
    } else if (mode == "Reset Cursor") {
        reset_cursor_texture();
        set_cursor_meta(host, mode, String());
        if (verbose) { UtilityFunctions::print(vformat("[Cursor] %s | Reset Cursor | texture=<system>", label)); }
    } else if (mode == "Set Visibility") {
        bool visible = props.get("visible", true).operator bool();
        if (input) { input->set_mouse_mode(visible ? Input::MOUSE_MODE_VISIBLE : Input::MOUSE_MODE_HIDDEN); }
        set_cursor_meta(host, mode, String());
        if (host) { host->set_meta("_gdlink_cursor_last_visible", visible); }
        if (verbose) {
            UtilityFunctions::print(
                    vformat("[Cursor] %s | Set Visibility | visible=%s", label, visible ? "true" : "false"));
        }
    } else if (mode == "Set Behavior") {
        bool visible = props.get("visible", true).operator bool();
        String behavior = props.get("behavior", "Default").operator String();
        if (input) { input->set_mouse_mode(mode_from_behavior(behavior, visible)); }
        set_cursor_meta(host, mode, String());
        if (host) {
            host->set_meta("_gdlink_cursor_last_visible", visible);
            host->set_meta("_gdlink_cursor_last_behavior", behavior);
        }
        if (verbose) {
            UtilityFunctions::print(vformat("[Cursor] %s | Set Behavior | behavior=%s visible=%s", label, behavior,
                    visible ? "true" : "false"));
        }
    } else if (mode == "Animate Cursor") {
        _animation_frames = collect_frames(props);
        _animation_hotspot = hotspot;
        _animation_offset = cursor_offset;
        _animation_scale = cursor_scale;
        _animation_flip_h = flip_h;
        _animation_flip_v = flip_v;
        _animation_rotation_steps = rotation_steps;
        _animation_loop = props.get("loop", true).operator bool();
        _animation_verbose = verbose;
        _animation_label = label;
        _animation_runtime_node = runtime_node;
        _animation_host = host;
        _animation_frame_index = 0;
        _animation_tick_counter = 0;
        double fps = Math::max(1.0, props.get("fps", 8.0).operator double());
        _animation_frame_ticks = Math::max(1, (int32_t)Math::round(60.0 / fps));
        _animation_active = _animation_frames.size() > 0;

        if (_animation_active) {
            bool ok = apply_cursor_texture(_animation_frames[0], _animation_hotspot, _animation_flip_h,
                    _animation_flip_v, _animation_scale, _animation_offset, _animation_rotation_steps);
            set_cursor_meta(host, mode, ok ? _animation_frames[0] : String(), 0);
        }
        if (verbose) {
            UtilityFunctions::print(vformat(
                    "[Cursor] %s | Animate Cursor | frames=%d fps=%.1f loop=%s flip_h=%s flip_v=%s scale=%.2f offset=(%.1f,%.1f) rot=%d",
                    label, _animation_frames.size(), fps, _animation_loop ? "true" : "false",
                    _animation_flip_h ? "true" : "false", _animation_flip_v ? "true" : "false", _animation_scale,
                    _animation_offset.x, _animation_offset.y, _animation_rotation_steps * 90));
        }
    } else if (verbose) {
        UtilityFunctions::print(vformat("[Cursor] %s | Unsupported mode=%s", label, mode));
    }
}

void CursorExecutor::_on_tick() {
    if (!_animation_active || _animation_frames.size() <= 1) { return; }
    _animation_tick_counter++;
    if (_animation_tick_counter < _animation_frame_ticks) { return; }
    _animation_tick_counter = 0;
    _animation_frame_index++;
    if (_animation_frame_index >= _animation_frames.size()) {
        if (_animation_loop) {
            _animation_frame_index = 0;
        } else {
            _animation_frame_index = _animation_frames.size() - 1;
            _animation_active = false;
        }
    }

    String path = _animation_frames[_animation_frame_index];
    bool ok = apply_cursor_texture(path, _animation_hotspot, _animation_flip_h, _animation_flip_v, _animation_scale,
            _animation_offset, _animation_rotation_steps);
    set_cursor_meta(_animation_host, "Animate Cursor", ok ? path : String(), _animation_frame_index);
    if (_animation_verbose) {
        UtilityFunctions::print(vformat("[Cursor] %s | Animate Cursor Frame | frame=%d texture=%s ok=%s",
                _animation_label, _animation_frame_index + 1, path, ok ? "true" : "false"));
    }
}
