/**
 * SoundExecutor
 *
 * Modes: Play, Stop, Pause, Resume
 * Supports 2D and 3D spatial audio via AudioStreamPlayer / AudioStreamPlayer3D.
 */

#include "sound_executor.h"
#include "../core/brick_schema.h"
#include "../core/path_policy.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/audio_stream_player2d.hpp>
#include <godot_cpp/classes/audio_stream_player3d.hpp>
#include <godot_cpp/classes/audio_stream_wav.hpp>
#include <godot_cpp/classes/audio_effect.hpp>
#include <godot_cpp/classes/audio_effect_panner.hpp>
#include <godot_cpp/classes/audio_effect_pitch_shift.hpp>
#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <cmath>

using namespace godot;

GDLINK_BRICK_SCHEMA(SoundExecutor) {
    s.id("sound")
            .name("Sound")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("System")
            .menu_slot(305)
            .menu_separator()
            .icon("AudioStreamPlayer");
    s.dimension("Shared")
            .hosts({ "Node2D", "Node3D", "Control" })
            .menu_icons("AudioStreamPlayer", "AudioStreamPlayer")
            .menu_tooltip(
                    "Plays, stops, or adjusts audio. Use spatial playback when the sound should come from a 2D or 3D location.");
    s.prop_string("sound_path", "").label("Sound Path").tooltip("Path to audio file (e.g. res://sounds/beep.wav)");
    s.prop_string("bus", "Master")
            .label("Output Bus")
            .tooltip(
                    "Audio bus the sound plays through (e.g. Music, SFX - add them in the Audio bus layout). With Mode Bus Volume: the bus whose volume Volume % / Vol (dB) set. Unknown names play through Master.");
    s.prop_option("mode", "Play",
             { "Play", "Stop", "Pause", "Resume", "Seek To", "Seek Forward", "Seek Backward", "Bus Volume" })
            .label("Mode")
            .tooltip(
                    "Mono = non-positional AudioStreamPlayer, Stereo = left/right panning, Spatial = AudioStreamPlayer2D/3D.")
            .hint("option_aliases", gdl_dict({ { "Seek", "Seek To" } }));
    s.prop_option("audio_mode", "Mono", { "Mono", "Stereo", "Spatial" })
            .label("Audio Mode")
            .tooltip(
                    "Mono: centered non-positional playback. Stereo: simple left/right panning. Spatial: 2D/3D positional falloff.");
    s.prop_float("volume_percent", 100.0)
            .label("Volume %")
            .tooltip("Master volume (0 = mute, 100 = full). Combined with Vol (dB) trim.")
            .min(0.0)
            .max(100.0)
            .pack_group("vol");
    s.prop_float("volume_db", 0.0)
            .label("Vol (dB)")
            .tooltip("Fine-tune trim in decibels, added on top of Volume %. 0 dB = no change.")
            .min(-80.0)
            .max(6.0)
            .pack_group("vol");
    s.prop_float("speed", 1.0)
            .label("Speed")
            .tooltip("Playback rate (0.5 = half speed, 2.0 = double). Independent from Pitch.")
            .min(0.01)
            .max(4.0)
            .pack_group("rate");
    s.prop_float("pitch_semitones", 0.0)
            .label("Pitch (semi)")
            .tooltip(
                    "Transpose in semitones (+12 = octave up, -12 = octave down). Uses pitch shift so Speed remains playback rate.")
            .min(-24.0)
            .max(24.0)
            .pack_group("rate");
    s.prop_float("seek_seconds", 5.0)
            .label("Seek Sec")
            .tooltip("Seconds used by Seek To / Seek Forward / Seek Backward")
            .min(0.0)
            .max(36000.0)
            .visible_if("mode", gdl_array({ "Seek To", "Seek Forward", "Seek Backward" }));
    s.prop_bool("expose_playback", false)
            .label("Expose")
            .tooltip("Write playback position, duration, percent, and playing state into variables");
    s.prop_option("expose_scope", "Local", { "Local", "Global" })
            .label("Scope")
            .tooltip("Where exposed playback variables are written")
            .visible_if("expose_playback", true);
    s.prop_variable("expose_position_var", "")
            .label("Position Var")
            .tooltip("Destination variable for current playback position in seconds")
            .visible_if("expose_playback", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_duration_var", "")
            .label("Duration Var")
            .tooltip("Destination variable for loaded track duration in seconds")
            .visible_if("expose_playback", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_percent_var", "")
            .label("Percent Var")
            .tooltip("Destination variable for normalized playback percent 0-1")
            .visible_if("expose_playback", true)
            .variable_scope_property("expose_scope");
    s.prop_variable("expose_playing_var", "")
            .label("Playing Var")
            .tooltip("Destination variable for playback state")
            .visible_if("expose_playback", true)
            .variable_scope_property("expose_scope");
    s.prop_string("expose_prefix", "sound")
            .label("Prefix")
            .tooltip("Compatibility fallback when explicit output variables are empty")
            .visible_if("expose_playback", true);
    s.prop_bool("loop", false).label("Loop").tooltip("Loop sound indefinitely");
    s.prop_option("loop_source", "Button", { "Button", "Variable" })
            .label("Loop Source")
            .tooltip("Button uses the Loop toggle. Variable reads Bool or Int (0=off, nonzero=on).");
    s.prop_variable("loop_variable", "")
            .label("Loop Var")
            .tooltip("Bool or Int variable that controls looping at runtime")
            .visible_if("loop_source", "Variable")
            .variable_scope_property("loop_scope");
    s.prop_option("loop_scope", "Local", { "Local", "Global" })
            .label("Loop Scope")
            .tooltip("Where to read Loop Var. Local reads this object. Global reads a shared variable.")
            .visible_if("loop_source", "Variable");
    s.prop_bool("use_3d_sound", false)
            .label("Spatial Sound")
            .tooltip("Plays as Spatial whatever Audio Mode says (older scenes); prefer Audio Mode")
            .hidden()
            .pack_group("dist");
    s.prop_float("stereo_pan", 0.0)
            .label("Pan")
            .tooltip("[Stereo] -1 = left, 0 = center, 1 = right.")
            .min(-1.0)
            .max(1.0)
            .visible_if("audio_mode", gdl_array({ "Stereo", "Stereo Pan" }))
            .pack_group("dist");
    s.prop_float("max_distance", 100.0)
            .label("Max Dist")
            .tooltip("[Spatial] Maximum hearing distance")
            .min(1.0)
            .max(1000.0)
            .visible_if("audio_mode", "Spatial")
            .pack_group("dist");
    s.prop_float("attenuation", 1.0)
            .label("Atten")
            .tooltip("[Spatial] How quickly sound fades with distance")
            .min(0.1)
            .max(10.0)
            .visible_if("audio_mode", "Spatial")
            .pack_group("dist");
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log sound player type, path, volume, pitch, and spatial settings (controlled by ladybug button)")
            .hidden();
}

namespace {

const char *SOUND_PLAYER_META_KEY = "_audio_player_sound";
const char *SOUND_OWNER_META_KEY = "_audio_player_sound_owner";
const char *SOUND_SOURCE_META_KEY = "_audio_player_sound_source";
const char *SOUND_LAST_VOLUME_META_KEY = "_audio_player_sound_last_volume";
const char *SOUND_LAST_PITCH_META_KEY = "_audio_player_sound_last_pitch";
const char *SOUND_LAST_PITCH_SHIFT_META_KEY = "_audio_player_sound_last_pitch_shift";
const char *SOUND_LAST_MAX_META_KEY = "_audio_player_sound_last_max";
const char *SOUND_LAST_ATTEN_META_KEY = "_audio_player_sound_last_atten";
const char *SOUND_LAST_PAN_META_KEY = "_audio_player_sound_last_pan";
const char *SOUND_LAST_AUDIO_MODE_META_KEY = "_audio_player_sound_last_audio_mode";
const char *SOUND_LAST_EXPOSE_MS_META_KEY = "_audio_player_sound_last_expose_ms";
const char *SOUND_LAST_MAINTENANCE_MS_META_KEY = "_audio_player_sound_last_maintenance_ms";
const char *SOUND_DIAG_LAST_REPORT_MS_META_KEY = "_audio_player_sound_diag_last_report_ms";
const char *SOUND_DIAG_EXEC_COUNT_META_KEY = "_audio_player_sound_diag_exec_count";
const char *SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY = "_audio_player_sound_diag_active_skip_count";
const char *SOUND_DIAG_LOAD_COUNT_META_KEY = "_audio_player_sound_diag_load_count";
const char *SOUND_DIAG_CREATE_COUNT_META_KEY = "_audio_player_sound_diag_create_count";
const char *SOUND_DIAG_RESTART_COUNT_META_KEY = "_audio_player_sound_diag_restart_count";
const char *SOUND_DIAG_SOURCE_CHANGE_COUNT_META_KEY = "_audio_player_sound_diag_source_change_count";
const uint64_t SOUND_PLAYBACK_EXPOSE_INTERVAL_MS = 500;
const uint64_t SOUND_LIVE_MAINTENANCE_INTERVAL_MS = 500;
const uint64_t SOUND_DIAG_REPORT_INTERVAL_MS = 2000;
const uint64_t SOUND_TIMING_REPORT_THRESHOLD_MS = 16;

enum SoundPlayerKind {
    SOUND_PLAYER_STANDARD,
    SOUND_PLAYER_SPATIAL_2D,
    SOUND_PLAYER_SPATIAL_3D,
};

double volume_percent_to_db(double percent) {
    percent = Math::clamp(percent, 0.0, 100.0);
    if (percent <= 0.0) { return -80.0; }
    return 20.0 * std::log10(percent / 100.0);
}

double resolve_volume_db(const Dictionary &props) {
    // Master percent plus a dB trim.
    double master_db = volume_percent_to_db((double)props.get("volume_percent", 100.0));
    double trim_db = (double)props.get("volume_db", 0.0);
    return master_db + trim_db;
}

double resolve_playback_speed(const Dictionary &props) { return (double)props.get("speed", 1.0); }

double resolve_pitch_shift_scale(const Dictionary &props) {
    double semitones = (double)props.get("pitch_semitones", 0.0);
    return std::pow(2.0, semitones / 12.0);
}

String normalize_audio_mode(const String &audio_mode) {
    if (audio_mode == "Flat") { return "Mono"; }
    if (audio_mode == "Stereo Pan") { return "Stereo"; }
    return audio_mode;
}

bool should_use_stereo_pan_bus(const String &audio_mode, double stereo_pan) {
    return audio_mode == "Stereo" && Math::abs(stereo_pan) > 0.001;
}

bool is_web_runtime() {
    OS *os = OS::get_singleton();
    return os && os->has_feature("web");
}

int64_t get_meta_int(Object *owner, const char *key) {
    if (!owner || !owner->has_meta(key)) { return 0; }
    return owner->get_meta(key, 0).operator int64_t();
}

uint64_t sound_ticks_msec() {
    Time *time_singleton = Time::get_singleton();
    return time_singleton ? time_singleton->get_ticks_msec() : 0;
}

void bump_meta_int(Object *owner, const char *key) {
    if (!owner) { return; }
    owner->set_meta(key, get_meta_int(owner, key) + 1);
}

void maybe_report_sound_diag(Object *diag_owner, const String &brick_name, Node *target, const String &mode,
        const String &source_id, const String &previous_source, bool cached, bool kind_match, bool playing,
        bool paused) {
    Time *time_singleton = Time::get_singleton();
    uint64_t now_ms = time_singleton ? time_singleton->get_ticks_msec() : 0;
    if (!diag_owner || now_ms == 0) { return; }

    uint64_t last_ms = (uint64_t)get_meta_int(diag_owner, SOUND_DIAG_LAST_REPORT_MS_META_KEY);
    if (last_ms > 0 && now_ms - last_ms < SOUND_DIAG_REPORT_INTERVAL_MS) { return; }
    diag_owner->set_meta(SOUND_DIAG_LAST_REPORT_MS_META_KEY, (int64_t)now_ms);

    const int64_t exec_count = get_meta_int(diag_owner, SOUND_DIAG_EXEC_COUNT_META_KEY);
    const int64_t active_skip_count = get_meta_int(diag_owner, SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY);
    const int64_t load_count = get_meta_int(diag_owner, SOUND_DIAG_LOAD_COUNT_META_KEY);
    const int64_t create_count = get_meta_int(diag_owner, SOUND_DIAG_CREATE_COUNT_META_KEY);
    const int64_t restart_count = get_meta_int(diag_owner, SOUND_DIAG_RESTART_COUNT_META_KEY);
    const int64_t source_change_count = get_meta_int(diag_owner, SOUND_DIAG_SOURCE_CHANGE_COUNT_META_KEY);

    UtilityFunctions::print(vformat(
            "[SoundDiag] brick=%s target=%s mode=%s exec=%d active_skip=%d loads=%d creates=%d restarts=%d source_changes=%d cached=%s kind_match=%s playing=%s paused=%s source=%s prev=%s",
            brick_name, target ? String(target->get_name()) : String("<none>"), mode, exec_count, active_skip_count,
            load_count, create_count, restart_count, source_change_count, cached ? "true" : "false",
            kind_match ? "true" : "false", playing ? "true" : "false", paused ? "true" : "false", source_id,
            previous_source));

    diag_owner->set_meta(SOUND_DIAG_EXEC_COUNT_META_KEY, (int64_t)0);
    diag_owner->set_meta(SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY, (int64_t)0);
    diag_owner->set_meta(SOUND_DIAG_LOAD_COUNT_META_KEY, (int64_t)0);
    diag_owner->set_meta(SOUND_DIAG_CREATE_COUNT_META_KEY, (int64_t)0);
    diag_owner->set_meta(SOUND_DIAG_RESTART_COUNT_META_KEY, (int64_t)0);
    diag_owner->set_meta(SOUND_DIAG_SOURCE_CHANGE_COUNT_META_KEY, (int64_t)0);
}

// The bus a Sound plays through (Output Bus, default Master): an unknown name falls back to Master.
StringName resolve_output_bus(const Dictionary &props) {
    String name = props.get("bus", String("Master")).operator String();
    AudioServer *audio_server = AudioServer::get_singleton();
    if (name.is_empty() || !audio_server || audio_server->get_bus_index(StringName(name)) < 0) {
        return StringName("Master");
    }
    return StringName(name);
}

StringName ensure_sound_bus(Node *target, const String &owner_name, double pitch_shift_scale, double stereo_pan,
        bool stereo_pan_enabled, const StringName &base_bus = StringName("Master")) {
    bool web_runtime = is_web_runtime();
    // Web Compatibility can report active playback while producing no audible
    // output after inserting live bus effects. Keep web on the Master bus.
    if (web_runtime) { return base_bus; }

    bool needs_pitch_shift = !web_runtime && Math::abs(pitch_shift_scale - 1.0) > 0.001;
    if (!needs_pitch_shift && !stereo_pan_enabled) { return base_bus; }

    AudioServer *audio_server = AudioServer::get_singleton();
    if (!audio_server || !target) { return base_bus; }

    String bus_name = String("GDLinkSound_") + String::num_uint64((int64_t)target->get_instance_id()) + String("_") +
            String::num_uint64(owner_name.hash());
    StringName bus_name_sn(bus_name);
    int32_t bus_idx = audio_server->get_bus_index(bus_name_sn);
    if (bus_idx < 0) {
        audio_server->add_bus();
        bus_idx = audio_server->get_bus_count() - 1;
        audio_server->set_bus_name(bus_idx, bus_name);
        audio_server->set_bus_send(bus_idx, base_bus);
        audio_server->set_bus_volume_db(bus_idx, 0.0f);
    }

    Ref<AudioEffectPitchShift> pitch_effect;
    int32_t pitch_effect_idx = -1;
    Ref<AudioEffectPanner> panner_effect;
    int32_t panner_effect_idx = -1;
    int32_t effect_count = audio_server->get_bus_effect_count(bus_idx);
    for (int32_t i = 0; i < effect_count; i++) {
        Ref<AudioEffect> effect = audio_server->get_bus_effect(bus_idx, i);
        Ref<AudioEffectPitchShift> maybe_pitch = effect;
        if (maybe_pitch.is_valid()) {
            pitch_effect = maybe_pitch;
            pitch_effect_idx = i;
            continue;
        }
        Ref<AudioEffectPanner> maybe_panner = effect;
        if (maybe_panner.is_valid()) {
            panner_effect = maybe_panner;
            panner_effect_idx = i;
        }
    }

    if (needs_pitch_shift && pitch_effect.is_null()) {
        pitch_effect.instantiate();
        audio_server->add_bus_effect(bus_idx, pitch_effect);
        pitch_effect_idx = audio_server->get_bus_effect_count(bus_idx) - 1;
    }
    if (stereo_pan_enabled && panner_effect.is_null()) {
        panner_effect.instantiate();
        audio_server->add_bus_effect(bus_idx, panner_effect);
        panner_effect_idx = audio_server->get_bus_effect_count(bus_idx) - 1;
    }

    if (pitch_effect_idx >= 0) {
        if (pitch_effect.is_valid()) {
            pitch_effect->set_pitch_scale((float)Math::clamp(pitch_shift_scale, 0.25, 4.0));
            pitch_effect->set_oversampling(4);
            pitch_effect->set_fft_size(AudioEffectPitchShift::FFT_SIZE_2048);
        }
        audio_server->set_bus_effect_enabled(bus_idx, pitch_effect_idx, needs_pitch_shift);
    }
    if (panner_effect_idx >= 0) {
        if (panner_effect.is_valid()) { panner_effect->set_pan((float)Math::clamp(stereo_pan, -1.0, 1.0)); }
        audio_server->set_bus_effect_enabled(bus_idx, panner_effect_idx, stereo_pan_enabled);
    }
    return bus_name_sn;
}

SoundPlayerKind determine_player_kind(Node *target, const String &audio_mode, bool legacy_spatial) {
    bool use_spatial = audio_mode == "Spatial" || legacy_spatial;
    if (!use_spatial) { return SOUND_PLAYER_STANDARD; }
    if (Object::cast_to<Node3D>(target)) { return SOUND_PLAYER_SPATIAL_3D; }
    if (Object::cast_to<Node2D>(target)) { return SOUND_PLAYER_SPATIAL_2D; }
    return SOUND_PLAYER_STANDARD;
}

bool player_matches_kind(Node *player, SoundPlayerKind kind) {
    if (!player) { return false; }
    switch (kind) {
        case SOUND_PLAYER_STANDARD: return Object::cast_to<AudioStreamPlayer>(player) != nullptr;
        case SOUND_PLAYER_SPATIAL_2D: return Object::cast_to<AudioStreamPlayer2D>(player) != nullptr;
        case SOUND_PLAYER_SPATIAL_3D: return Object::cast_to<AudioStreamPlayer3D>(player) != nullptr;
    }
    return false;
}

String player_kind_label(SoundPlayerKind kind) {
    switch (kind) {
        case SOUND_PLAYER_SPATIAL_2D: return "AudioStreamPlayer2D";
        case SOUND_PLAYER_SPATIAL_3D: return "AudioStreamPlayer3D";
        case SOUND_PLAYER_STANDARD:
        default: return "AudioStreamPlayer";
    }
}

String current_player_label(Node *player) {
    if (Object::cast_to<AudioStreamPlayer3D>(player)) { return "AudioStreamPlayer3D"; }
    if (Object::cast_to<AudioStreamPlayer2D>(player)) { return "AudioStreamPlayer2D"; }
    if (Object::cast_to<AudioStreamPlayer>(player)) { return "AudioStreamPlayer"; }
    return "None";
}

Node *get_cached_player(Node *target) {
    if (!target || !target->has_meta(SOUND_PLAYER_META_KEY)) { return nullptr; }

    Variant cached = target->get_meta(SOUND_PLAYER_META_KEY);
    Object *obj = cached.operator Object *();
    if (!obj) { return nullptr; }

    Node *player = Object::cast_to<Node>(obj);
    if (player && !player->is_inside_tree()) { return nullptr; }
    return player;
}

bool is_player_playing(Node *player) {
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) { return asp->is_playing(); }
    if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) { return asp2d->is_playing(); }
    if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) { return asp3d->is_playing(); }
    return false;
}

bool is_player_paused(Node *player) {
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) { return asp->get_stream_paused(); }
    if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) {
        return asp2d->get_stream_paused();
    }
    if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) {
        return asp3d->get_stream_paused();
    }
    return false;
}

double get_player_position(Node *player) {
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) { return asp->get_playback_position(); }
    if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) {
        return asp2d->get_playback_position();
    }
    if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) {
        return asp3d->get_playback_position();
    }
    return 0.0;
}

Ref<AudioStream> get_player_stream(Node *player) {
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) { return asp->get_stream(); }
    if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) { return asp2d->get_stream(); }
    if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) { return asp3d->get_stream(); }
    return Ref<AudioStream>();
}

double get_stream_length(const Ref<AudioStream> &stream) {
    return stream.is_valid() ? Math::max(stream->get_length(), 0.0) : 0.0;
}

void seek_player(Node *player, double position_seconds) {
    if (!player) { return; }
    Ref<AudioStream> stream = get_player_stream(player);
    double duration = get_stream_length(stream);
    if (duration > 0.0) {
        position_seconds = Math::clamp(position_seconds, 0.0, duration);
    } else {
        position_seconds = Math::max(position_seconds, 0.0);
    }
    bool was_paused = is_player_paused(player);
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) {
        asp->play(position_seconds);
        asp->set_stream_paused(was_paused);
    } else if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) {
        asp2d->play(position_seconds);
        asp2d->set_stream_paused(was_paused);
    } else if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) {
        asp3d->play(position_seconds);
        asp3d->set_stream_paused(was_paused);
    }
}

void write_scoped_variable(Node *runtime_node, const String &scope, const String &name, const Variant &value) {
    if (!runtime_node || name.is_empty()) { return; }
    if (scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("set_variable")) { globals->call("set_variable", name, value); }
        return;
    }
    Node *owner = runtime_node->get_parent();
    if (!owner) { return; }
    Dictionary locals = owner->get_meta("local_variables", Dictionary()).operator Dictionary();
    locals[name] = value;
    owner->set_meta("local_variables", locals);
}

bool read_scoped_variable(Node *runtime_node, const String &scope, const String &name, Variant &out_value) {
    if (!runtime_node || name.is_empty()) { return false; }
    if (scope == "Global") {
        Node *globals = runtime_node->get_node_or_null(NodePath("/root/GDLinkGlobals"));
        if (globals && globals->has_method("has_variable") && globals->call("has_variable", name).operator bool()) {
            out_value = globals->call("get_variable", name);
            return out_value.get_type() != Variant::NIL;
        }
        return false;
    }
    Node *owner = runtime_node->get_parent();
    if (!owner || !owner->has_meta("local_variables")) { return false; }
    Dictionary locals = owner->get_meta("local_variables", Dictionary()).operator Dictionary();
    if (!locals.has(name)) { return false; }
    out_value = locals[name];
    return out_value.get_type() != Variant::NIL;
}

bool variant_to_bool(const Variant &value) {
    if (value.get_type() == Variant::BOOL) { return value.operator bool(); }
    if (value.get_type() == Variant::INT) { return value.operator int64_t() != 0; }
    if (value.get_type() == Variant::FLOAT) { return !Math::is_zero_approx(value.operator double()); }
    if (value.get_type() == Variant::STRING) {
        String text = value.operator String();
        text = text.strip_edges().to_lower();
        return text == "true" || text == "1" || text == "yes" || text == "on";
    }
    return false;
}

void expose_playback(Node *runtime_node, Node *player, const Dictionary &props, bool force = false) {
    if (!props.get("expose_playback", false).operator bool()) { return; }
    Node *target = runtime_node ? runtime_node->get_parent() : nullptr;
    Time *time_singleton = Time::get_singleton();
    uint64_t now_ms = time_singleton ? time_singleton->get_ticks_msec() : 0;
    if (!force && target && now_ms > 0) {
        uint64_t last_ms = target->has_meta(SOUND_LAST_EXPOSE_MS_META_KEY)
                ? (uint64_t)target->get_meta(SOUND_LAST_EXPOSE_MS_META_KEY, 0).operator int64_t()
                : 0;
        if (last_ms > 0 && now_ms - last_ms < SOUND_PLAYBACK_EXPOSE_INTERVAL_MS) { return; }
    }
    String scope = props.get("expose_scope", "Local").operator String();
    String prefix = props.get("expose_prefix", "sound").operator String();
    if (prefix.is_empty()) { prefix = "sound"; }
    Ref<AudioStream> stream = get_player_stream(player);
    double duration = get_stream_length(stream);
    double position = get_player_position(player);
    double percent = duration > 0.0 ? Math::clamp(position / duration, 0.0, 1.0) : 0.0;
    String position_var = props.get("expose_position_var", "").operator String();
    String duration_var = props.get("expose_duration_var", "").operator String();
    String percent_var = props.get("expose_percent_var", "").operator String();
    String playing_var = props.get("expose_playing_var", "").operator String();
    write_scoped_variable(runtime_node, scope, position_var.is_empty() ? prefix + "_position" : position_var, position);
    write_scoped_variable(runtime_node, scope, duration_var.is_empty() ? prefix + "_duration" : duration_var, duration);
    write_scoped_variable(runtime_node, scope, percent_var.is_empty() ? prefix + "_percent" : percent_var, percent);
    write_scoped_variable(
            runtime_node, scope, playing_var.is_empty() ? prefix + "_playing" : playing_var, is_player_playing(player));
    if (target && now_ms > 0) { target->set_meta(SOUND_LAST_EXPOSE_MS_META_KEY, (int64_t)now_ms); }
}

void apply_live_properties(Node *player, const Ref<AudioStream> &stream, bool assign_stream, double volume_db,
        double playback_speed, double max_distance, double attenuation, double stereo_pan, const StringName &bus_name) {
    if (!player) { return; }

    playback_speed = Math::clamp(playback_speed, 0.01, 4.0);

    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(player)) {
        if (assign_stream) { asp->set_stream(stream); }
        asp->set_volume_db(volume_db);
        asp->set_pitch_scale(playback_speed);
        asp->set_bus(bus_name);
        return;
    }

    if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(player)) {
        if (assign_stream) { asp2d->set_stream(stream); }
        asp2d->set_volume_db(volume_db);
        asp2d->set_pitch_scale(playback_speed);
        asp2d->set_bus(bus_name);
        asp2d->set_max_distance(max_distance);
        asp2d->set_attenuation(attenuation);
        asp2d->set_panning_strength(Math::abs(stereo_pan));
        asp2d->set_position(Vector2(Math::clamp(stereo_pan, -1.0, 1.0) * max_distance, 0.0));
        return;
    }

    if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(player)) {
        if (assign_stream) { asp3d->set_stream(stream); }
        asp3d->set_volume_db(volume_db);
        asp3d->set_pitch_scale(playback_speed);
        asp3d->set_bus(bus_name);
        asp3d->set_max_distance(max_distance);
        asp3d->set_unit_size(attenuation);
        asp3d->set_attenuation_model(AudioStreamPlayer3D::ATTENUATION_INVERSE_DISTANCE);
    }
}

double resolve_player_pitch_scale(double playback_speed, double pitch_shift_scale) {
    if (is_web_runtime()) { return Math::clamp(playback_speed * pitch_shift_scale, 0.01, 4.0); }
    return playback_speed;
}

Ref<AudioStream> build_tone_stream(const String &sound_path, bool loop) {
    if (!sound_path.begins_with("tone:")) { return Ref<AudioStream>(); }

    PackedStringArray parts = sound_path.substr(5).split(":");
    double frequency = parts.size() > 0 ? parts[0].to_float() : 440.0;
    double duration = parts.size() > 1 ? parts[1].to_float() : 1.5;
    double amplitude = parts.size() > 2 ? parts[2].to_float() : 0.35;

    if (frequency <= 0.0) { frequency = 440.0; }
    duration = Math::clamp(duration, 0.1, 10.0);
    amplitude = Math::clamp(amplitude, 0.0, 1.0);

    const int mix_rate = 44100;
    const int sample_count = (int)(duration * mix_rate);
    PackedByteArray pcm_data;
    pcm_data.resize((int64_t)sample_count * 2);

    for (int i = 0; i < sample_count; i++) {
        double t = (double)i / (double)mix_rate;
        double sample_value = Math::sin(t * frequency * Math::TAU) * amplitude;
        int16_t pcm = (int16_t)(sample_value * 32767.0);
        pcm_data.encode_s16((int64_t)i * 2, pcm);
    }

    Ref<AudioStreamWAV> tone_stream;
    tone_stream.instantiate();
    tone_stream->set_format(AudioStreamWAV::FORMAT_16_BITS);
    tone_stream->set_mix_rate(mix_rate);
    tone_stream->set_stereo(false);
    tone_stream->set_data(pcm_data);
    tone_stream->set_loop_mode(loop ? AudioStreamWAV::LOOP_FORWARD : AudioStreamWAV::LOOP_DISABLED);

    return tone_stream;
}

void log_verbose(const String &brick_name, const String &mode, Node *player, bool verbose, const String &sound_path,
        double volume_db, double playback_speed, double pitch_shift_scale, bool loop, double max_distance,
        double attenuation, double stereo_pan) {
    if (!verbose) { return; }
    UtilityFunctions::print("[Sound] " + brick_name + " | " + mode + " | player=" + current_player_label(player) +
            " path=" + sound_path + " vol=" + String::num_real(volume_db) +
            " speed=" + String::num_real(playback_speed) + " pitch=" + String::num_real(pitch_shift_scale) +
            " pan=" + String::num_real(stereo_pan) + " loop=" + (loop ? "true" : "false") +
            " max=" + String::num_real(max_distance) + " atten=" + String::num_real(attenuation));
}

} // namespace

void SoundExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &SoundExecutor::execute);
}

SoundExecutor::SoundExecutor() { set_brick_type(TYPE_EXECUTOR); }

void SoundExecutor::execute(Node *runtime_node) {
    if (!runtime_node) return;

    Node *target = runtime_node->get_parent();
    if (!target) return;

    Dictionary props = get_properties();
    bump_meta_int(this, SOUND_DIAG_EXEC_COUNT_META_KEY);

    String sound_path = props.get("sound_path", "").operator String();
    String mode = props.get("mode", "Play").operator String();
    // Bus Volume (settings sliders for effects and music): sets the Output Bus's
    // own volume from Volume % / Vol (dB) - e.g. bound to a slider's value - for everything playing through it.
    if (mode == "Bus Volume") {
        AudioServer *audio_server = AudioServer::get_singleton();
        StringName bus = resolve_output_bus(props);
        int32_t idx = audio_server ? audio_server->get_bus_index(bus) : -1;
        if (idx >= 0) { audio_server->set_bus_volume_db(idx, (float)resolve_volume_db(props)); }
        return;
    }
    String audio_mode = props.get("audio_mode", "Mono").operator String();
    audio_mode = normalize_audio_mode(audio_mode);
    double volume_db = resolve_volume_db(props);
    double playback_speed = Math::clamp(resolve_playback_speed(props), 0.01, 4.0);
    double pitch_shift_scale = Math::clamp(resolve_pitch_shift_scale(props), 0.25, 4.0);
    double player_pitch_scale = resolve_player_pitch_scale(playback_speed, pitch_shift_scale);
    bool loop = props.get("loop", false).operator bool();
    if (props.get("loop_source", "Button").operator String() == "Variable") {
        Variant loop_value;
        if (read_scoped_variable(runtime_node, props.get("loop_scope", "Local").operator String(),
                    props.get("loop_variable", "").operator String(), loop_value)) {
            loop = variant_to_bool(loop_value);
        }
    }
    bool use_3d = props.get("use_3d_sound", false).operator bool();
    double max_distance = (double)props.get("max_distance", 100.0);
    double attenuation = (double)props.get("attenuation", 1.0);
    double stereo_pan = Math::clamp((double)props.get("stereo_pan", 0.0), -1.0, 1.0);
    bool verbose = props.get("verbose", false).operator bool();
    SoundPlayerKind desired_kind = determine_player_kind(target, audio_mode, use_3d);
    StringName bus_name = ensure_sound_bus(target, String(get_name()), pitch_shift_scale, stereo_pan,
            should_use_stereo_pan_bus(audio_mode, stereo_pan), resolve_output_bus(props));
    Ref<AudioStream> stream;

    // Resolve sound source from metadata if prefixed with "_".
    // A scene may store either a String path or an AudioStream resource.
    if (sound_path.begins_with("_")) {
        String meta_key = sound_path.substr(1);
        if (target->has_meta(meta_key)) {
            Variant meta_value = target->get_meta(meta_key);
            if (meta_value.get_type() == Variant::STRING) {
                sound_path = meta_value.operator String();
            } else if (meta_value.get_type() == Variant::OBJECT) {
                Object *meta_object = meta_value.operator Object *();
                AudioStream *meta_stream = Object::cast_to<AudioStream>(meta_object);
                if (meta_stream) { stream = Ref<AudioStream>(meta_stream); }
            }
        }
    }
    String source_id = sound_path;

    // Get or create cached audio player
    Node *cached_player = get_cached_player(target);

    // Handle Stop/Pause/Resume on existing player
    if (mode == "Stop") {
        bool was_playing = cached_player && is_player_playing(cached_player);
        bool was_paused = cached_player && is_player_paused(cached_player);
        if (!cached_player || (!was_playing && !was_paused)) {
            bump_meta_int(this, SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY);
            if (verbose)
                maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                        cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                        was_playing, was_paused);
            return;
        }
        if (cached_player) {
            AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(cached_player);
            AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(cached_player);
            AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(cached_player);
            if (asp) asp->stop();
            if (asp2d) asp2d->stop();
            if (asp3d) asp3d->stop();
        }
        expose_playback(runtime_node, cached_player, props, true);
        if (verbose)
            maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                    cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                    cached_player && is_player_playing(cached_player),
                    cached_player && is_player_paused(cached_player));
        log_verbose(String(get_name()), "Stop", cached_player, verbose, sound_path, volume_db, playback_speed,
                pitch_shift_scale, loop, max_distance, attenuation, stereo_pan);
        return;
    } else if (mode == "Pause") {
        bool was_playing = cached_player && is_player_playing(cached_player);
        bool was_paused = cached_player && is_player_paused(cached_player);
        if (!cached_player || !was_playing || was_paused) {
            bump_meta_int(this, SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY);
            if (verbose)
                maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                        cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                        was_playing, was_paused);
            return;
        }
        if (cached_player) {
            AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(cached_player);
            AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(cached_player);
            AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(cached_player);
            if (asp) asp->set_stream_paused(true);
            if (asp2d) asp2d->set_stream_paused(true);
            if (asp3d) asp3d->set_stream_paused(true);
        }
        expose_playback(runtime_node, cached_player, props, true);
        if (verbose)
            maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                    cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                    cached_player && is_player_playing(cached_player),
                    cached_player && is_player_paused(cached_player));
        log_verbose(String(get_name()), "Pause", cached_player, verbose, sound_path, volume_db, playback_speed,
                pitch_shift_scale, loop, max_distance, attenuation, stereo_pan);
        return;
    } else if (mode == "Resume") {
        bool was_playing = cached_player && is_player_playing(cached_player);
        bool was_paused = cached_player && is_player_paused(cached_player);
        if (!cached_player || !was_paused) {
            bump_meta_int(this, SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY);
            if (verbose)
                maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                        cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                        was_playing, was_paused);
            return;
        }
        if (cached_player) {
            AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(cached_player);
            AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(cached_player);
            AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(cached_player);
            if (asp) asp->set_stream_paused(false);
            if (asp2d) asp2d->set_stream_paused(false);
            if (asp3d) asp3d->set_stream_paused(false);
        }
        expose_playback(runtime_node, cached_player, props, true);
        if (verbose)
            maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                    cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                    cached_player && is_player_playing(cached_player),
                    cached_player && is_player_paused(cached_player));
        log_verbose(String(get_name()), "Resume", cached_player, verbose, sound_path, volume_db, playback_speed,
                pitch_shift_scale, loop, max_distance, attenuation, stereo_pan);
        return;
    } else if (mode == "Seek To" || mode == "Seek Forward" || mode == "Seek Backward") {
        if (cached_player) {
            double seek_seconds = Math::max((double)props.get("seek_seconds", 0.0), 0.0);
            double position = get_player_position(cached_player);
            if (mode == "Seek To") {
                position = seek_seconds;
            } else if (mode == "Seek Forward") {
                position += seek_seconds;
            } else {
                position -= seek_seconds;
            }
            seek_player(cached_player, position);
        }
        expose_playback(runtime_node, cached_player, props, true);
        if (verbose)
            maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, String(),
                    cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                    cached_player && is_player_playing(cached_player),
                    cached_player && is_player_paused(cached_player));
        log_verbose(String(get_name()), mode, cached_player, verbose, sound_path, volume_db, playback_speed,
                pitch_shift_scale, loop, max_distance, attenuation, stereo_pan);
        return;
    }

    // Play mode — need a valid sound path
    uint64_t timing_start_ms = sound_ticks_msec();
    uint64_t load_ms = 0;
    uint64_t create_ms = 0;
    uint64_t apply_ms = 0;
    uint64_t play_ms = 0;
    String owner_name = String(get_name());
    String previous_owner = target->has_meta(SOUND_OWNER_META_KEY)
            ? target->get_meta(SOUND_OWNER_META_KEY, "").operator String()
            : String();
    String previous_source = target->has_meta(SOUND_SOURCE_META_KEY)
            ? target->get_meta(SOUND_SOURCE_META_KEY, "").operator String()
            : String();
    bool cached_kind_match = cached_player && player_matches_kind(cached_player, desired_kind);
    bool cached_playing = cached_player && is_player_playing(cached_player);
    bool cached_paused = cached_player && is_player_paused(cached_player);
    if (previous_owner == owner_name && !previous_source.is_empty() && previous_source != source_id) {
        bump_meta_int(this, SOUND_DIAG_SOURCE_CHANGE_COUNT_META_KEY);
    }
    if (cached_player && cached_kind_match && previous_owner == owner_name && previous_source == source_id &&
            cached_playing && !cached_paused) {
        bump_meta_int(this, SOUND_DIAG_ACTIVE_SKIP_COUNT_META_KEY);
        apply_live_properties(cached_player, Ref<AudioStream>(), false, volume_db, player_pitch_scale, max_distance,
                attenuation, stereo_pan, bus_name);
        target->set_meta(SOUND_LAST_VOLUME_META_KEY, volume_db);
        target->set_meta(SOUND_LAST_PITCH_META_KEY, playback_speed);
        target->set_meta(SOUND_LAST_PITCH_SHIFT_META_KEY, pitch_shift_scale);
        target->set_meta(SOUND_LAST_MAX_META_KEY, max_distance);
        target->set_meta(SOUND_LAST_ATTEN_META_KEY, attenuation);
        target->set_meta(SOUND_LAST_PAN_META_KEY, stereo_pan);
        target->set_meta(SOUND_LAST_AUDIO_MODE_META_KEY, audio_mode);
        expose_playback(runtime_node, cached_player, props);
        if (verbose)
            maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, previous_source, true,
                    cached_kind_match, cached_playing, cached_paused);
        return;
    }

    if (stream.is_null()) { stream = build_tone_stream(sound_path, loop); }

    if (stream.is_null()) {
        if (sound_path.is_empty()) return;
        bump_meta_int(this, SOUND_DIAG_LOAD_COUNT_META_KEY);
        uint64_t phase_start_ms = sound_ticks_msec();
        stream = GDLinkPathPolicy::load_resource(sound_path, "Sound", "AudioStream");
        uint64_t phase_end_ms = sound_ticks_msec();
        load_ms = phase_end_ms >= phase_start_ms ? phase_end_ms - phase_start_ms : 0;
        if (stream.is_null()) return;
    }

    // Apply loop directly to the resolved stream.
    // Duplicating AudioStreamWAV here proved fragile in visual/manual playback.
    Ref<AudioStream> play_stream = stream;
    AudioStreamWAV *wav = Object::cast_to<AudioStreamWAV>(play_stream.ptr());
    if (wav) {
        wav->set_loop_mode(loop ? AudioStreamWAV::LOOP_FORWARD : AudioStreamWAV::LOOP_DISABLED);
    } else {
        // For Ogg/MP3, set loop property generically
        if (play_stream->has_method("set_loop")) { play_stream->call("set_loop", loop); }
    }

    // Create player if needed (or type mismatch)
    bool need_new = !cached_player;
    if (cached_player) {
        if (!player_matches_kind(cached_player, desired_kind)) need_new = true;
    }

    if (need_new) {
        bump_meta_int(this, SOUND_DIAG_CREATE_COUNT_META_KEY);
        uint64_t phase_start_ms = sound_ticks_msec();
        if (cached_player) { cached_player->queue_free(); }

        if (desired_kind == SOUND_PLAYER_SPATIAL_3D) {
            AudioStreamPlayer3D *player3d = memnew(AudioStreamPlayer3D);
            target->add_child(player3d);
            player3d->set_max_distance(max_distance);
            player3d->set_unit_size(attenuation);
            player3d->set_attenuation_model(AudioStreamPlayer3D::ATTENUATION_INVERSE_DISTANCE);
            cached_player = player3d;
        } else if (desired_kind == SOUND_PLAYER_SPATIAL_2D) {
            AudioStreamPlayer2D *player2d_spatial = memnew(AudioStreamPlayer2D);
            target->add_child(player2d_spatial);
            player2d_spatial->set_max_distance(max_distance);
            player2d_spatial->set_attenuation(attenuation);
            player2d_spatial->set_panning_strength(Math::abs(stereo_pan));
            player2d_spatial->set_position(Vector2(stereo_pan * max_distance, 0.0));
            cached_player = player2d_spatial;
        } else {
            AudioStreamPlayer *player2d = memnew(AudioStreamPlayer);
            target->add_child(player2d);
            cached_player = player2d;
        }

        target->set_meta(SOUND_PLAYER_META_KEY, cached_player);
        uint64_t phase_end_ms = sound_ticks_msec();
        create_ms = phase_end_ms >= phase_start_ms ? phase_end_ms - phase_start_ms : 0;
    }

    bool should_restart = need_new || previous_owner != owner_name || previous_source != source_id ||
            !is_player_playing(cached_player) || is_player_paused(cached_player);
    if (should_restart) { bump_meta_int(this, SOUND_DIAG_RESTART_COUNT_META_KEY); }

    uint64_t phase_start_ms = sound_ticks_msec();
    apply_live_properties(cached_player, play_stream, should_restart, volume_db, player_pitch_scale, max_distance,
            attenuation, stereo_pan, bus_name);
    uint64_t phase_end_ms = sound_ticks_msec();
    apply_ms = phase_end_ms >= phase_start_ms ? phase_end_ms - phase_start_ms : 0;

    phase_start_ms = sound_ticks_msec();
    if (AudioStreamPlayer *asp = Object::cast_to<AudioStreamPlayer>(cached_player)) {
        if (should_restart) { asp->play(); }
    } else if (AudioStreamPlayer2D *asp2d = Object::cast_to<AudioStreamPlayer2D>(cached_player)) {
        if (should_restart) { asp2d->play(); }
    } else if (AudioStreamPlayer3D *asp3d = Object::cast_to<AudioStreamPlayer3D>(cached_player)) {
        if (should_restart) { asp3d->play(); }
    }
    phase_end_ms = sound_ticks_msec();
    play_ms = phase_end_ms >= phase_start_ms ? phase_end_ms - phase_start_ms : 0;

    target->set_meta(SOUND_OWNER_META_KEY, owner_name);
    target->set_meta(SOUND_SOURCE_META_KEY, source_id);
    target->set_meta(SOUND_LAST_VOLUME_META_KEY, volume_db);
    target->set_meta(SOUND_LAST_PITCH_META_KEY, playback_speed);
    target->set_meta(SOUND_LAST_PITCH_SHIFT_META_KEY, pitch_shift_scale);
    target->set_meta(SOUND_LAST_MAX_META_KEY, max_distance);
    target->set_meta(SOUND_LAST_ATTEN_META_KEY, attenuation);
    target->set_meta(SOUND_LAST_PAN_META_KEY, stereo_pan);
    target->set_meta(SOUND_LAST_AUDIO_MODE_META_KEY, audio_mode);
    expose_playback(runtime_node, cached_player, props, true);
    if (verbose) {
        maybe_report_sound_diag(this, String(get_name()), target, mode, source_id, previous_source,
                cached_player != nullptr, cached_player && player_matches_kind(cached_player, desired_kind),
                cached_player && is_player_playing(cached_player), cached_player && is_player_paused(cached_player));
    }
    uint64_t timing_end_ms = sound_ticks_msec();
    uint64_t total_ms = timing_end_ms >= timing_start_ms ? timing_end_ms - timing_start_ms : 0;
    if (verbose && (should_restart || total_ms >= SOUND_TIMING_REPORT_THRESHOLD_MS)) {
        UtilityFunctions::print(vformat(
                "[SoundTiming] brick=%s target=%s source=%s restart=%s new_player=%s load_ms=%d create_ms=%d apply_ms=%d play_ms=%d total_ms=%d",
                String(get_name()), String(target->get_name()), source_id, should_restart ? "true" : "false",
                need_new ? "true" : "false", load_ms, create_ms, apply_ms, play_ms, total_ms));
    }
    log_verbose(String(get_name()), "Play", cached_player, verbose, sound_path, volume_db, playback_speed,
            pitch_shift_scale, loop, max_distance, attenuation, stereo_pan);
}

void SoundExecutor::_on_tick() {
    Node *manager = get_parent();
    if (!manager) { return; }

    Node *runtime_node = manager->get_parent();
    if (!runtime_node) { return; }

    Node *target = runtime_node->get_parent();
    if (!target) { return; }

    Dictionary props = get_properties();
    String mode = props.get("mode", "Play").operator String();
    if (mode != "Play") { return; }

    String owner_name = target->has_meta(SOUND_OWNER_META_KEY)
            ? target->get_meta(SOUND_OWNER_META_KEY, "").operator String()
            : String();
    if (owner_name != String(get_name())) { return; }

    Node *cached_player = get_cached_player(target);
    if (!cached_player) { return; }

    double volume_db = resolve_volume_db(props);
    double playback_speed = Math::clamp(resolve_playback_speed(props), 0.01, 4.0);
    double pitch_shift_scale = Math::clamp(resolve_pitch_shift_scale(props), 0.25, 4.0);
    double player_pitch_scale = resolve_player_pitch_scale(playback_speed, pitch_shift_scale);
    double max_distance = (double)props.get("max_distance", 100.0);
    double attenuation = (double)props.get("attenuation", 1.0);
    double stereo_pan = Math::clamp((double)props.get("stereo_pan", 0.0), -1.0, 1.0);
    bool verbose = props.get("verbose", false).operator bool();

    double last_volume = target->has_meta(SOUND_LAST_VOLUME_META_KEY)
            ? target->get_meta(SOUND_LAST_VOLUME_META_KEY, volume_db).operator double()
            : volume_db;
    double last_pitch = target->has_meta(SOUND_LAST_PITCH_META_KEY)
            ? target->get_meta(SOUND_LAST_PITCH_META_KEY, playback_speed).operator double()
            : playback_speed;
    double last_pitch_shift = target->has_meta(SOUND_LAST_PITCH_SHIFT_META_KEY)
            ? target->get_meta(SOUND_LAST_PITCH_SHIFT_META_KEY, pitch_shift_scale).operator double()
            : pitch_shift_scale;
    double last_max = target->has_meta(SOUND_LAST_MAX_META_KEY)
            ? target->get_meta(SOUND_LAST_MAX_META_KEY, max_distance).operator double()
            : max_distance;
    double last_atten = target->has_meta(SOUND_LAST_ATTEN_META_KEY)
            ? target->get_meta(SOUND_LAST_ATTEN_META_KEY, attenuation).operator double()
            : attenuation;
    double last_pan = target->has_meta(SOUND_LAST_PAN_META_KEY)
            ? target->get_meta(SOUND_LAST_PAN_META_KEY, stereo_pan).operator double()
            : stereo_pan;

    String audio_mode = props.get("audio_mode", "Mono").operator String();
    audio_mode = normalize_audio_mode(audio_mode);
    String last_audio_mode = target->has_meta(SOUND_LAST_AUDIO_MODE_META_KEY)
            ? target->get_meta(SOUND_LAST_AUDIO_MODE_META_KEY, audio_mode).operator String()
            : audio_mode;

    bool changed = Math::abs(volume_db - last_volume) > 0.001 || Math::abs(playback_speed - last_pitch) > 0.001 ||
            Math::abs(pitch_shift_scale - last_pitch_shift) > 0.001 || Math::abs(max_distance - last_max) > 0.001 ||
            Math::abs(attenuation - last_atten) > 0.001 || Math::abs(stereo_pan - last_pan) > 0.001 ||
            audio_mode != last_audio_mode;

    Time *time_singleton = Time::get_singleton();
    uint64_t now_ms = time_singleton ? time_singleton->get_ticks_msec() : 0;
    bool maintenance_due = true;
    if (now_ms > 0) {
        uint64_t last_maintenance_ms = target->has_meta(SOUND_LAST_MAINTENANCE_MS_META_KEY)
                ? (uint64_t)target->get_meta(SOUND_LAST_MAINTENANCE_MS_META_KEY, 0).operator int64_t()
                : 0;
        maintenance_due =
                last_maintenance_ms == 0 || now_ms - last_maintenance_ms >= SOUND_LIVE_MAINTENANCE_INTERVAL_MS;
    }

    if (!changed) {
        if (maintenance_due) {
            if (now_ms > 0) { target->set_meta(SOUND_LAST_MAINTENANCE_MS_META_KEY, (int64_t)now_ms); }
            expose_playback(runtime_node, cached_player, props);
        }
        return;
    }

    if (now_ms > 0) { target->set_meta(SOUND_LAST_MAINTENANCE_MS_META_KEY, (int64_t)now_ms); }

    StringName bus_name = ensure_sound_bus(target, String(get_name()), pitch_shift_scale, stereo_pan,
            should_use_stereo_pan_bus(audio_mode, stereo_pan), resolve_output_bus(props));
    apply_live_properties(cached_player, Ref<AudioStream>(), false, volume_db, player_pitch_scale, max_distance,
            attenuation, stereo_pan, bus_name);

    if (verbose && changed) {
        UtilityFunctions::print("[Sound] " + String(get_name()) +
                " | Live Update | player=" + current_player_label(cached_player) +
                " vol=" + String::num_real(volume_db) + " speed=" + String::num_real(playback_speed) +
                " pitch=" + String::num_real(pitch_shift_scale) + " pan=" + String::num_real(stereo_pan) +
                " max=" + String::num_real(max_distance) + " atten=" + String::num_real(attenuation));
    }

    target->set_meta(SOUND_LAST_VOLUME_META_KEY, volume_db);
    target->set_meta(SOUND_LAST_PITCH_META_KEY, playback_speed);
    target->set_meta(SOUND_LAST_PITCH_SHIFT_META_KEY, pitch_shift_scale);
    target->set_meta(SOUND_LAST_MAX_META_KEY, max_distance);
    target->set_meta(SOUND_LAST_ATTEN_META_KEY, attenuation);
    target->set_meta(SOUND_LAST_PAN_META_KEY, stereo_pan);
    target->set_meta(SOUND_LAST_AUDIO_MODE_META_KEY, audio_mode);
    expose_playback(runtime_node, cached_player, props);
}
