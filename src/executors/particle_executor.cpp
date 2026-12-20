/**
 * ParticleExecutor
 * Particle Executor (2D + 3D)
 *
 * Controls GPUParticles2D / CPUParticles2D / GPUParticles3D / CPUParticles3D emission states.
 * Actions: Emit, Stop, One-Shot, Burst (fire a one-shot copy of an effect at a point).
 */

#include "particle_executor.h"
#include "../core/brick_schema.h"
#include "../core/node_lookup.h"
#include "../core/path_policy.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/cpu_particles2d.hpp>
#include <godot_cpp/classes/gpu_particles2d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/cpu_particles3d.hpp>
#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDLINK_BRICK_SCHEMA(ParticleExecutor) {
    s.id("particle")
            .name("Particle")
            .category(LogicBrick::TYPE_EXECUTOR)
            .menu("Visuals")
            .menu_slot(207)
            .icon("GPUParticles2D");
    s.dimension("Shared").menu_tooltip(
            "Starts or stops particle emission or plays a burst at a point. Supports 2D and 3D particle effects.");
    s.prop_option("action", "Emit", { "Emit", "Stop", "One-Shot", "Burst" })
            .label("Action")
            .tooltip(
                    "Emit starts or continues the burst. Stop halts emission. One-Shot restarts and fires one burst. Burst fires a one-shot copy of an effect at this node or at a point (dust, sparks), which stays put and removes itself.");
    s.prop_string("target_node", "")
            .label("Target")
            .tooltip(
                    "Particle node name or relative path (empty = self/first particle descendant). Burst copies this emitter when no Effect scene is set.");
    s.prop_string("particle_scene", "")
            .label("Effect")
            .tooltip(
                    "Burst: a scene whose root (or first child) is a GPU/CPU particle node, e.g. res://fx/Dust.tscn. Empty = copy the Target emitter.")
            .visible_if("action", "Burst");
    s.prop_option("burst_at", "Host", { "Host", "Position" })
            .label("At")
            .tooltip("Burst: at this node, or at the Position (bind it to a Ray hit point, a foot, ...).")
            .visible_if("action", "Burst")
            .pack_group("burst_at");
    s.prop_option("parent_to", "Scene", { "Scene", "Host" })
            .label("Parent")
            .tooltip("Burst: Scene keeps the effect where it fired when this node moves on; Host makes it follow.")
            .visible_if("action", "Burst")
            .pack_group("burst_at");
    s.prop("burst_position", "vector3", Variant(Vector3(0.0, 0.0, 0.0)))
            .label("Position")
            .tooltip("Burst: world position (2D uses X/Y).")
            .visible_if("action", "Burst")
            .visible_if("burst_at", "Position")
            .hint("whole_vector_binding", true);
    s.prop_bool("align_to_normal", false)
            .label("Align")
            .tooltip("Burst: turn the effect's +Y to the Normal (dust on a wall or ceiling).")
            .visible_if("action", "Burst")
            .pack_group("burst_align");
    s.prop("burst_normal", "vector3", Variant(Vector3(0.0, 1.0, 0.0)))
            .label("Normal")
            .tooltip("Burst: surface normal (bind it to a Ray hit normal).")
            .visible_if("action", "Burst")
            .visible_if("align_to_normal", true)
            .hint("whole_vector_binding", true);
    s.prop_int("amount", 0)
            .label("Amount")
            .tooltip("Burst: particles in the burst. 0 = the effect's own amount.")
            .min(0)
            .max(10000)
            .visible_if("action", "Burst")
            .pack_group("burst_amount");
    s.prop_int("max_alive", 16)
            .label("Max Alive")
            .tooltip("Burst: most effects alive at once from this brick; the oldest is removed first.")
            .min(1)
            .max(256)
            .visible_if("action", "Burst")
            .pack_group("burst_amount");
    s.prop_float("speed_scale", 1.0)
            .label("Speed")
            .tooltip("Emission simulation speed scale")
            .min(0.0)
            .max(100.0)
            .visible_if("action", gdl_array({ "Emit", "Stop", "One-Shot" }));
    s.prop_float("amount_multiplier", 1.0)
            .label("Count")
            .tooltip("Scales the particle amount against the emitter's base amount")
            .min(0.0)
            .max(100.0)
            .visible_if("action", gdl_array({ "Emit", "Stop", "One-Shot" }));
    s.prop_bool("verbose", false)
            .label("Verbose")
            .tooltip("Log particle operations (controlled by ladybug button)")
            .hidden();
}

namespace {

const char *PARTICLE_BASE_AMOUNT_META = "_particle_base_amount";

static bool is_particle_node(Node *node) {
    return Object::cast_to<GPUParticles2D>(node) != nullptr || Object::cast_to<CPUParticles2D>(node) != nullptr ||
            Object::cast_to<GPUParticles3D>(node) != nullptr || Object::cast_to<CPUParticles3D>(node) != nullptr;
}

static Node *find_particle_descendant(Node *root) {
    if (!root) { return nullptr; }
    if (is_particle_node(root)) { return root; }
    for (int i = 0; i < root->get_child_count(); i++) {
        Node *found = find_particle_descendant(root->get_child(i));
        if (found) { return found; }
    }
    return nullptr;
}

static Node *resolve_particle_target(Node *context, const String &target_name) {
    Node *base = context;
    if (!target_name.is_empty()) {
        base = target_name == "self" ? context : NodeLookup::find_host_first(target_name, context);
        if (!base) { return nullptr; }
    }

    if (is_particle_node(base)) { return base; }

    Node *descendant = find_particle_descendant(base);
    if (descendant) { return descendant; }

    if (base != context) {
        if (is_particle_node(context)) { return context; }
        return find_particle_descendant(context);
    }

    return nullptr;
}

static String particle_node_label(Node *node) {
    if (Object::cast_to<GPUParticles2D>(node)) { return "GPUParticles2D"; }
    if (Object::cast_to<CPUParticles2D>(node)) { return "CPUParticles2D"; }
    if (Object::cast_to<GPUParticles3D>(node)) { return "GPUParticles3D"; }
    if (Object::cast_to<CPUParticles3D>(node)) { return "CPUParticles3D"; }
    return node ? node->get_class() : String("None");
}

static int get_base_amount(Node *particle) {
    if (!particle) { return 0; }
    if (particle->has_meta(PARTICLE_BASE_AMOUNT_META)) { return (int)particle->get_meta(PARTICLE_BASE_AMOUNT_META, 0); }

    Variant amount_variant = particle->get("amount");
    int amount = amount_variant.get_type() == Variant::NIL ? 0 : (int)amount_variant;
    if (amount < 0) { amount = 0; }
    particle->set_meta(PARTICLE_BASE_AMOUNT_META, amount);
    return amount;
}

static void apply_amount_multiplier(Node *particle, double multiplier) {
    if (!particle) { return; }

    int base_amount = get_base_amount(particle);
    int applied_amount = (int)Math::round((double)base_amount * multiplier);
    if (applied_amount < 1) { applied_amount = 1; }
    Variant current_amount_variant = particle->get("amount");
    int current_amount =
            current_amount_variant.get_type() == Variant::NIL ? applied_amount : (int)current_amount_variant;
    if (current_amount != applied_amount) { particle->set("amount", applied_amount); }
}

static void apply_speed_scale(Node *particle, double speed_scale) {
    if (!particle) { return; }
    particle->set("speed_scale", Math::clamp(speed_scale, 0.0, 100.0));
}

static void set_particle_emitting(Node *particle, bool emitting) {
    if (!particle) { return; }
    particle->set("emitting", emitting);
}

static void set_particle_one_shot(Node *particle, bool one_shot) {
    if (!particle) { return; }
    particle->set("one_shot", one_shot);
}

static void restart_particle(Node *particle) {
    if (!particle) { return; }
    if (particle->has_method("restart")) {
        particle->call("restart");
    } else {
        set_particle_emitting(particle, false);
        set_particle_emitting(particle, true);
    }
}

static void log_verbose(const String &brick_name, const String &action, Node *particle, const String &target_name,
        double speed_scale, double amount_multiplier, bool verbose) {
    if (!verbose) { return; }

    UtilityFunctions::print("[Particle] " + brick_name + " | " + action + " | target=" + particle_node_label(particle) +
            " name=" + target_name + " speed=" + String::num_real(speed_scale) +
            " amount_mult=" + String::num_real(amount_multiplier));
}

// The particle node inside a Burst instance (the root itself, or the first particle descendant).
static Node *burst_particle_of(Node *instance) { return find_particle_descendant(instance); }

static double burst_lifetime(Node *particle) {
    double lifetime = particle ? (double)particle->get("lifetime") : 1.0;
    double randomness = particle ? (double)particle->get("randomness") : 0.0;
    double speed = particle ? MAX((double)particle->get("speed_scale"), 0.01) : 1.0;
    return lifetime * (1.0 + randomness) / speed + 0.1;
}

} // namespace

// Burst: a one-shot copy of an effect at the host or a point, left in the scene so it stays put when the host
// moves on, freed after its lifetime. max_alive recycles the oldest so a held trigger cannot flood the tree.
void ParticleExecutor::burst(Node *runtime_node, Node *context, Node *emitter, const Dictionary &props, bool verbose) {
    String scene_path = props.get("particle_scene", "").operator String().strip_edges();
    Node *instance = nullptr;
    if (!scene_path.is_empty()) {
        Ref<PackedScene> scene = GDLinkPathPolicy::load_resource(scene_path, "Particle", "PackedScene");
        if (scene.is_valid()) instance = scene->instantiate();
    } else if (emitter) {
        instance = emitter->duplicate();
        if (instance) instance->set_name(String(emitter->get_name()) + "Burst");
    }
    Node *particle = burst_particle_of(instance);
    if (!instance || !particle) {
        if (instance) instance->queue_free();
        if (verbose)
            UtilityFunctions::print("[Particle] " + String(get_name()) + " | Burst | no particle scene or emitter");
        return;
    }

    String parent_to = props.get("parent_to", "Scene").operator String();
    Node *parent = context;
    if (parent_to == "Scene") {
        SceneTree *tree = context->get_tree();
        parent = tree && tree->get_current_scene() ? tree->get_current_scene() : context->get_parent();
        if (!parent) parent = context;
    }

    // Prune freed instances, then make room.
    Array live;
    for (int i = 0; i < burst_instances.size(); i++) {
        Object *obj = ObjectDB::get_instance(ObjectID((uint64_t)(int64_t)burst_instances[i]));
        if (obj) live.append(burst_instances[i]);
    }
    burst_instances = live;
    int max_alive = MAX((int)(int64_t)props.get("max_alive", 16), 1);
    while (burst_instances.size() >= max_alive) {
        Node *oldest = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID((uint64_t)(int64_t)burst_instances[0])));
        if (oldest) oldest->queue_free();
        burst_instances.remove_at(0);
    }

    parent->add_child(instance, true);   // readable unique names (DustBurst, DustBurst2...)
    String burst_at = props.get("burst_at", "Host").operator String();
    Vector3 at3 = props.get("burst_position", Vector3());
    Vector3 normal = props.get("burst_normal", Vector3(0, 1, 0));
    bool align = props.get("align_to_normal", false).operator bool();
    Node3D *instance3d = Object::cast_to<Node3D>(instance);
    Node2D *instance2d = Object::cast_to<Node2D>(instance);
    if (instance3d) {
        Node3D *host3d = Object::cast_to<Node3D>(context);
        Vector3 position = burst_at == "Position" ? at3 : (host3d ? host3d->get_global_position() : Vector3());
        Basis basis;
        if (align && normal.length_squared() > 0.000001)
            basis = Basis(Quaternion(Vector3(0, 1, 0), normal.normalized()));
        instance3d->set_global_transform(Transform3D(basis, position));
    } else if (instance2d) {
        Node2D *host2d = Object::cast_to<Node2D>(context);
        Vector2 position =
                burst_at == "Position" ? Vector2(at3.x, at3.y) : (host2d ? host2d->get_global_position() : Vector2());
        instance2d->set_global_position(position);
        if (align && Vector2(normal.x, normal.y).length_squared() > 0.000001) {
            instance2d->set_global_rotation(
                    Vector2(normal.x, normal.y).angle() + Math::PI * 0.5);   // +Y-up art faces the normal
        }
    }

    int amount = (int)(int64_t)props.get("amount", 0);
    if (amount > 0) particle->set("amount", amount);
    set_particle_one_shot(particle, true);
    restart_particle(particle);
    set_particle_emitting(particle, true);

    burst_instances.append((int64_t)instance->get_instance_id());
    SceneTree *tree = instance->get_tree();
    if (tree) {
        Ref<SceneTreeTimer> timer = tree->create_timer(burst_lifetime(particle), false);
        timer->connect("timeout", Callable(instance, "queue_free"));
    }
    if (verbose) {
        Vector3 at = instance3d
                ? instance3d->get_global_position()
                : (instance2d ? Vector3(instance2d->get_global_position().x, instance2d->get_global_position().y, 0)
                              : Vector3());
        UtilityFunctions::print(vformat("[Particle] %s | Burst %s at (%.2f,%.2f,%.2f) n=(%.2f,%.2f,%.2f) amount=%d",
                String(get_name()), instance3d ? String("3D") : String("2D"), at.x, at.y, at.z, normal.x, normal.y,
                normal.z, (int)(int64_t)particle->get("amount")));
    }
}

void ParticleExecutor::_bind_methods() {
    ClassDB::bind_method(D_METHOD("execute", "runtime_node"), &ParticleExecutor::execute);
}

ParticleExecutor::ParticleExecutor() { set_brick_type(TYPE_EXECUTOR); }

void ParticleExecutor::execute(Node *runtime_node) {
    if (!runtime_node) { return; }

    Node *context = runtime_node->get_parent();
    if (!context) { return; }

    Dictionary props = LogicBrick::resolve_variable_bindings(runtime_node, get_properties(), this);

    String action = props.get("action", "Emit").operator String();
    String target_name = props.get("target_node", "").operator String();
    double speed_scale = (double)props.get("speed_scale", 1.0);
    double amount_multiplier = (double)props.get("amount_multiplier", 1.0);
    bool verbose = props.get("verbose", false).operator bool();

    if (action == "Burst") {
        burst(runtime_node, context, resolve_particle_target(context, target_name), props, verbose);
        return;
    }

    Node *particle = resolve_particle_target(context, target_name);
    if (!particle) {
        log_verbose(String(get_name()), action, nullptr, target_name, speed_scale, amount_multiplier, verbose);
        return;
    }

    apply_speed_scale(particle, speed_scale);
    apply_amount_multiplier(particle, amount_multiplier);

    if (action == "Stop") {
        set_particle_emitting(particle, false);
    } else if (action == "One-Shot") {
        set_particle_one_shot(particle, true);
        set_particle_emitting(particle, false);
        restart_particle(particle);
        set_particle_emitting(particle, true);
    } else {
        set_particle_one_shot(particle, false);
        set_particle_emitting(particle, true);
    }

    log_verbose(String(get_name()), action, particle, target_name, speed_scale, amount_multiplier, verbose);
}
