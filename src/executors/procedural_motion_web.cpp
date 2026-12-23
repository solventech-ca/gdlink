// ProceduralMotionRig, continued (see procedural_motion_executor.cpp for the overview).
// The web line and held things: web hang and control, glide, tow and reel, grab and release, capture.

#include "procedural_motion_internal.h"

using namespace godot;

bool ProceduralMotionRig::start_web(const Dictionary &p_props) {
    // Anchor Takeoff (a safety line, as jumping spiders drop): mid-jump or mid-fall, the line runs from where
    // the creature left the surface; catching on it turns the flight into a swing, and it then hangs (Hold).
    bool from_takeoff = p_props.get("anchor_mode", "Above").operator String() == "Takeoff";
    if (!ready_ok || (from_takeoff ? action != "air" : !action.is_empty())) return false;  // Takeoff: only in the air
    web_settings = p_props;
    double start_length = MAX((double)p_props.get("start_length", 0.3), 0.02);
    // The anchor: a bound world point, or straight above where the creature is now (drop from here).
    Variant a = p_props.get("web_anchor", Variant());
    bool use_point = p_props.get("anchor_mode", "Above").operator String() == "Point";
    Vector3 here = host->get_global_position();
    // Dropping off a wall: the thread must hang clear of it, and the creature's back faces away from it. Off a
    // floor or a ledge the back keeps the creature's current heading.
    Vector3 host_up = host->get_global_basis().get_column(1).normalized();
    Vector3 away = Vector3(host_up.x, 0.0, host_up.z);
    double clearance = 0.0;
    if (away.length() > 0.3) {
        web_back = away.normalized();
        double reach = 0.0;
        for (const Leg &l : legs) reach = MAX(reach, l.chain_length);
        clearance = reach * 0.6;
    } else {
        Vector3 fwd = host->get_global_basis().get_column(2);
        fwd.y = 0.0;
        web_back = fwd.length() > 1e-4 ? fwd.normalized() : Vector3(0, 0, 1);  // keeps its heading once upright
    }
    // The line hangs from the spinneret (the abdomen's tip, not the body's centre): where it will be once hanging
    // nose-down.
    Vector3 spin_off = p_props.get("spinneret_offset", Vector3(0, 0.05, -0.12));
    Vector3 hz0 = Vector3(0, -1, 0);
    Basis hang0(web_back.cross(hz0), web_back, hz0);
    Vector3 spin_here = here + hang0.xform(spin_off);
    web_anchor = use_point && a.get_type() == Variant::VECTOR3
            ? (Vector3)a
            : spin_here + Vector3(0, start_length, 0) + web_back * clearance;
    if (from_takeoff) {
        // The line must end on a surface, never in mid-air: toward where the creature
        // last left a surface, else straight up - the first surface a ray meets within Web Range. None: no line.
        // (Letting go of a line no longer counts as leaving a surface, so a second catch can't hang from the air.)
        double range = MAX((double)p_props.get("web_range", 6.0), 0.1);
        Ref<World3D> w = host->get_world_3d();
        if (w.is_null() || !w->get_direct_space_state()) return false;
        TypedArray<RID> ex;
        if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) ex.append(co->get_rid());
        uint32_t mask = (uint32_t)(int64_t)num("collision_mask", 1);
        bool found = false;
        // Also just below where it left: at an edge the body can sit 0.2 m out, and the line toward that spot can
        // skim over the corner; aimed 0.1 m lower it meets the edge's face.
        Vector3 tries[3] = { surface_leave - spin_here, surface_leave - Vector3(0, 0.1, 0) - spin_here,
            Vector3(0, 1, 0) };
        for (int i = 0; i < 3 && !found; i++) {
            if (tries[i].length() < 1e-3) continue;
            Vector3 to = spin_here + tries[i].normalized() * (i < 2 ? MIN(tries[i].length() + 0.3, range) : range);
            Dictionary hit = w->get_direct_space_state()->intersect_ray(
                    PhysicsRayQueryParameters3D::create(spin_here, to, mask, ex));
            // A wall or ceiling anchors at any height (the creature falls and swings from it); a floor only from above
            // - a line to the floor under a jump would hold nothing up.
            bool floorlike = ((Vector3)hit.get("normal", Vector3())).y > 0.7;
            if (!hit.is_empty() && (!floorlike || ((Vector3)hit["position"]).y > spin_here.y + 0.05)) {
                web_anchor = (Vector3)hit["position"] + (Vector3)hit["normal"] * 0.01;
                found = true;
            }
        }
        if (!found) return false;
    }
    web_length = MAX(web_anchor.distance_to(spin_here), 0.02);
    // Floor below the anchor.
    web_floor = here.y - 20.0;
    Ref<World3D> world = host->get_world_3d();
    if (world.is_valid() && world->get_direct_space_state()) {
        TypedArray<RID> exclude;
        if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) exclude.append(co->get_rid());
        Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(web_anchor + Vector3(0, -0.05, 0),
                web_anchor + Vector3(0, -50.0, 0), (uint32_t)(int64_t)num("collision_mask", 1), exclude);
        Dictionary hit = world->get_direct_space_state()->intersect_ray(q);
        if (!hit.is_empty()) web_floor = ((Vector3)hit["position"]).y;
    }
    web_sway = Vector2(0.18, 0.0);
    web_sway_v = Vector2();
    web_mode = "lower";
    web_climb_speed = MAX((double)p_props.get("climb_speed", 0.4), 0.0);
    web_swing = MAX((double)p_props.get("swing_strength", 8.0), 0.0);
    if (from_takeoff) {
        // The pendulum starts where the creature is, moving as it moves (its flight becomes the swing).
        Vector3 d = (spin_here - web_anchor) / web_length;
        web_sway = Vector2(Math::asin(CLAMP(d.z, -1.0, 1.0)), Math::asin(CLAMP(d.x, -1.0, 1.0)));
        Vector3 v = host_velocity();
        web_sway_v = Vector2(v.z, v.x) / MAX(web_length, 0.1);
        web_mode = "hold";
    }
    web_up_k = 0.0;
    for (Leg &l : legs) l.stepping = false;
    action = "web";
    act_t = 0.0;
    return true;
}

// Glide (Silk Sail): fired every
// tick while held, in the air only. The legs spread wide with silk between them (drawn by update_sail), the fall is
// held to Glide Fall and the creature drifts forward at Glide Speed (turning steers it). Inside an Area3D of the Lift
// Zone group it rises at that area's "lift" meta (else Lift Speed) instead. Nothing else can start meanwhile: an
// attack or a web line needs the feet or a free air action.
void ProceduralMotionRig::glide(const Dictionary &p_props, double p_delta) {
    if (!ready_ok || action != "air") return;
    CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host);
    if (!cb) return;
    glide_settings = p_props;
    glide_frame = (int64_t)Engine::get_singleton()->get_physics_frames();
    Basis b = host->get_global_basis().orthonormalized();
    Vector3 up = cb->get_up_direction().length() > 1e-4 ? cb->get_up_direction().normalized() : Vector3(0, 1, 0);
    Vector3 v = cb->get_velocity();
    double v_up = v.dot(up);
    Vector3 flat = v - up * v_up;
    double lift = 0.0;
    Ref<World3D> world = host->get_world_3d();
    String zone_group = p_props.get("lift_group", "lift_zone");
    if (world.is_valid() && world->get_direct_space_state() && !zone_group.is_empty()) {
        Ref<PhysicsPointQueryParameters3D> q;
        q.instantiate();
        q->set_position(host->get_global_position() + up * 0.1);
        q->set_collide_with_areas(true);
        q->set_collide_with_bodies(false);
        TypedArray<Dictionary> hits = world->get_direct_space_state()->intersect_point(q, 8);
        for (int i = 0; i < hits.size(); i++) {
            Area3D *area = Object::cast_to<Area3D>(Object::cast_to<Object>(((Dictionary)hits[i])["collider"]));
            if (area && area->is_in_group(zone_group))
                lift = MAX(lift, (double)area->get_meta("lift", (double)p_props.get("lift_speed", 3.0)));
        }
    }
    double dt = MAX(p_delta, 1e-4);
    if (lift > 0.0)
        v_up = Math::move_toward(v_up, lift,
                40.0 * dt);  // an up-current carries it (beats gravity: physics ticks run faster than the graph)
    else
        v_up = MAX(v_up, -MAX((double)p_props.get("glide_fall", 0.8), 0.0));  // the sail holds the fall
    Vector3 fwd = b.get_column(2) - up * b.get_column(2).dot(up);
    fwd = fwd.length() > 1e-4 ? fwd.normalized() : Vector3();
    double speed = MAX((double)p_props.get("glide_speed", 2.5), 0.0);
    if (lift > 0.0) speed *= 0.15;  // riding an up-current: barely drifting, so it stays in the column and rises
    flat = flat.lerp(fwd * speed, MIN(1.0, 2.5 * dt));
    cb->set_velocity(flat + up * v_up);
    gliding_lift = lift;
}

// The silk between the spread legs: a translucent fan from a point over the body through the foot tips in order round
// the body, shown while gliding (fading in and out with the spread).
void ProceduralMotionRig::update_sail() {
    if (sail_k < 0.02 || legs.size() < 3) {
        if (sail) sail->set_visible(false);
        return;
    }
    if (!sail) {
        sail = memnew(MeshInstance3D);
        sail->set_name("SilkSail");
        Ref<ImmediateMesh> im;
        im.instantiate();
        sail->set_mesh(im);
        Ref<StandardMaterial3D> mat;
        mat.instantiate();
        mat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
        mat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
        mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
        sail->set_material_override(mat);
        host->add_child(sail, false, Node::INTERNAL_MODE_BACK);
        sail->set_as_top_level(true);
    }
    Transform3D xf = host->get_global_transform();
    Vector3 centre = xf.xform(Vector3(0, 0.12, -0.05));
    std::vector<std::pair<double, Vector3>> tips;
    tips.reserve(legs.size());
    for (const Leg &l : legs) tips.push_back({ Math::atan2(l.home_local.x, l.home_local.z), l.planted });
    std::sort(tips.begin(), tips.end(),
            [](const std::pair<double, Vector3> &a, const std::pair<double, Vector3> &b) { return a.first < b.first; });
    Ref<ImmediateMesh> im = sail->get_mesh();
    im->clear_surfaces();
    Color col = Color(web_settings.get("thread_color", Color(0.95, 0.95, 0.92, 1.0)));
    col.a = 0.35 * sail_k;
    im->surface_begin(Mesh::PRIMITIVE_TRIANGLES);
    for (size_t i = 0; i < tips.size(); i++) {
        const Vector3 &a = tips[i].second;
        const Vector3 &b = tips[(i + 1) % tips.size()].second;
        im->surface_set_color(col);
        im->surface_add_vertex(centre);
        im->surface_set_color(col);
        im->surface_add_vertex(a);
        im->surface_set_color(col);
        im->surface_add_vertex(b);
    }
    im->surface_end();
    Ref<StandardMaterial3D> mat = sail->get_material_override();
    if (mat.is_valid()) {
        mat->set_albedo(col);
        mat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
    }
    sail->set_global_transform(Transform3D());
    sail->set_visible(true);
}

// Tow (the web line as a tow line on big light objects): a
// thread from the spinneret to the nearest RigidBody3D of the Tow Group in front (within 60 deg) and within Tow Range.
// The thread's length is fixed then; walking away pulls the body along once the thread is taut (at up to Drag Speed);
// it goes slack when the creature comes back. Release lets go. The legs keep walking.
bool ProceduralMotionRig::tow(const Dictionary &p_props) {
    if (!ready_ok || tow_id.is_valid() || !action.is_empty()) return false;
    Ref<World3D> world = host->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    Transform3D xf = host->get_global_transform();
    Basis b = xf.basis.orthonormalized();
    double range = MAX((double)p_props.get("tow_range", 6.0), 0.1);
    String group = p_props.get("tow_group", "towable");
    Ref<SphereShape3D> sphere;
    sphere.instantiate();
    sphere->set_radius(range);
    Ref<PhysicsShapeQueryParameters3D> q;
    q.instantiate();
    q->set_shape(sphere);
    q->set_transform(Transform3D(Basis(), xf.origin));
    q->set_collide_with_bodies(true);
    q->set_collide_with_areas(false);
    TypedArray<Dictionary> hits = world->get_direct_space_state()->intersect_shape(q, 32);
    RigidBody3D *best = nullptr;
    double best_d = 1e9;
    for (int i = 0; i < hits.size(); i++) {
        RigidBody3D *rb = Object::cast_to<RigidBody3D>(Object::cast_to<Object>(((Dictionary)hits[i])["collider"]));
        if (!rb || (!group.is_empty() && !rb->is_in_group(group))) continue;
        Vector3 to = rb->get_global_position() - xf.origin;
        double d = to.length();
        if (d > 1e-4 && to.normalized().dot(b.get_column(2)) < 0.5) continue;  // in front, within 60 deg
        if (d < best_d) {
            best_d = d;
            best = rb;
        }
    }
    if (!best || ObjectID(best->get_instance_id()) == held_id) return false;
    tow_settings = p_props;
    tow_id = best->get_instance_id();
    best->set_contact_monitor(true);  // to know what rides on it (a sled)
    best->set_max_contacts_reported(MAX(best->get_max_contacts_reported(), 8));
    // The line leaves the spinneret (this brick's Spinneret Offset - the abdomen tip) and holds the body where it first
    // meets it, its near side (not its middle).
    Vector3 spin = xf.xform((Vector3)p_props.get("spinneret_offset", Vector3(0, 0.05, -0.12)));
    Vector3 attach = best->get_global_position();
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) exclude.append(co->get_rid());
    Ref<PhysicsRayQueryParameters3D> rq = PhysicsRayQueryParameters3D::create(spin, attach, 0xFFFFFFFF, exclude);
    Dictionary hit = world->get_direct_space_state()->intersect_ray(rq);
    if (!hit.is_empty() && Object::cast_to<Object>(hit["collider"]) == best) attach = hit["position"];
    // Turned with the body about world up only (the spin measured each tick): the hold swings round with a leaf turning
    // behind the creature, but not as a ball rolls (its forward axis flipped over the top and the hold jumped to the
    // far side, yanking the line).
    tow_attach_local = attach - best->get_global_position();
    tow_yaw = 0.0;
    tow_wrapped = false;
    // Awake while towed: held still on the line a body fell asleep - and hung there when the line was let out.
    tow_could_sleep = best->is_able_to_sleep();
    best->set_can_sleep(false);
    // The creature passes through what it tows (else, tied on up close, walking round a leaf steps into it and
    // the line and the creature push each other about). Its feet
    // still stand on it.
    if (PhysicsBody3D *self = Object::cast_to<PhysicsBody3D>(host)) self->add_collision_exception_with(best);
    tow_length = MAX(spin.distance_to(attach), 0.3);
    tow_reel_time = 0.0;
    return true;
}

// Grab (the front legs lift, drop or throw small things and push or pull heavy ones): the nearest RigidBody3D of the
// Grab Group in front of the creature within Grab Range. One no heavier than Lift Mass is carried - held still in front
// of the head between the two front feet; a heavier one is dragged - it keeps its place in front of the creature
// (walking into it pushes, backing up pulls) with the front feet on its near side. The two front legs leave the gait
// meanwhile; the creature does not collide with what it holds.
bool ProceduralMotionRig::grab(const Dictionary &p_props) {
    if (!ready_ok || !hold_mode.is_empty() || !action.is_empty() || legs.size() < 4) return false;
    Ref<World3D> world = host->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    Transform3D xf = host->get_global_transform();
    Basis b = xf.basis.orthonormalized();
    double range = MAX((double)p_props.get("grab_range", 0.7), 0.05);
    String group = p_props.get("grab_group", "grabbable");
    Ref<SphereShape3D> sphere;
    sphere.instantiate();
    sphere->set_radius(range);
    Ref<PhysicsShapeQueryParameters3D> q;
    q.instantiate();
    q->set_shape(sphere);
    q->set_transform(Transform3D(Basis(), xf.origin + b.get_column(2) * range * 0.6 + b.get_column(1) * 0.05));
    q->set_collide_with_bodies(true);
    q->set_collide_with_areas(false);
    TypedArray<Dictionary> hits = world->get_direct_space_state()->intersect_shape(q, 16);
    RigidBody3D *best = nullptr;
    double best_d = 1e9;
    for (int i = 0; i < hits.size(); i++) {
        RigidBody3D *rb = Object::cast_to<RigidBody3D>(Object::cast_to<Object>(((Dictionary)hits[i])["collider"]));
        if (!rb || (!group.is_empty() && !rb->is_in_group(group))) continue;
        double d = rb->get_global_position().distance_to(xf.origin);
        if (d < best_d) {
            best_d = d;
            best = rb;
        }
    }
    if (!best) return false;
    hold_settings = p_props;
    held_id = best->get_instance_id();
    // Its size: the largest extent of its shapes (a sphere or box as a pebble / rock prefab has).
    hold_radius = 0.1;
    for (int i = 0; i < best->get_child_count(); i++) {
        CollisionShape3D *cs = Object::cast_to<CollisionShape3D>(best->get_child(i));
        if (cs && cs->get_shape().is_valid()) {
            hold_radius = MAX(hold_radius,
                    cs->get_shape()->get_debug_mesh()->get_aabb().get_longest_axis_size() * 0.5 *
                            best->get_global_basis().get_scale().x);
        }
    }
    hold_mode = best->get_mass() <= (double)p_props.get("lift_mass", 2.0) ? "carry" : "drag";
    if (PhysicsBody3D *self = Object::cast_to<PhysicsBody3D>(host)) self->add_collision_exception_with(best);
    if (hold_mode == "carry") {
        best->set_freeze_mode(RigidBody3D::FREEZE_MODE_KINEMATIC);
        best->set_freeze_enabled(true);
    } else {
        Vector3 rel = b.inverse().xform(best->get_global_position() - xf.origin);
        drag_local = Vector3(rel.x, 0.0, MAX(rel.z, 0.0));
    }
    // The two front-most legs (one each side) hold it.
    int left = -1, right = -1;
    for (int i = 0; i < (int)legs.size(); i++) {
        const Leg &l = legs[i];
        if (l.home_local.x >= 0.0 && (left < 0 || l.home_local.z > legs[left].home_local.z)) left = i;
        if (l.home_local.x < 0.0 && (right < 0 || l.home_local.z > legs[right].home_local.z)) right = i;
    }
    for (int i : { left, right }) {
        if (i < 0) continue;
        legs[i].held = true;
        legs[i].stepping = false;
    }
    return true;
}

void ProceduralMotionRig::end_tow() {
    if (RigidBody3D *towed_rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(tow_id)))
        towed_rb->set_can_sleep(tow_could_sleep);
    if (Node *towed = Object::cast_to<Node>(ObjectDB::get_instance(tow_id))) {
        if (PhysicsBody3D *self = Object::cast_to<PhysicsBody3D>(host)) {
            if (ObjectID(towed->get_instance_id()) != held_id) self->remove_collision_exception_with(towed);
        }
    }
    tow_id = ObjectID();
    tow_wrapped = false;
    tow_riders.clear();
    if (tow_line) tow_line->set_visible(false);
}

// Is the straight line between two points of the tow line blocked by something it would run over? Only fixed things
// count (ground, branches, walls - not the towed body, the creature or loose bodies such as a roll in the leaf), and
// not right at either end.
bool ProceduralMotionRig::tow_line_blocked(
        const Vector3 &p_from, const Vector3 &p_to, Object *p_towed, Vector3 *r_pos, Vector3 *r_normal) {
    Ref<World3D> world = host->get_world_3d();
    if (world.is_null() || !world->get_direct_space_state()) return false;
    TypedArray<RID> exclude;
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(host)) exclude.append(co->get_rid());
    if (CollisionObject3D *co = Object::cast_to<CollisionObject3D>(p_towed)) exclude.append(co->get_rid());
    double len = p_from.distance_to(p_to);
    for (int tries = 0; tries < 4; tries++) {
        Ref<PhysicsRayQueryParameters3D> q =
                PhysicsRayQueryParameters3D::create(p_from, p_to, (uint32_t)(int64_t)num("collision_mask", 1), exclude);
        Dictionary hit = world->get_direct_space_state()->intersect_ray(q);
        if (hit.is_empty()) return false;
        Object *c = Object::cast_to<Object>(hit["collider"]);
        if (Object::cast_to<RigidBody3D>(c) || Object::cast_to<CharacterBody3D>(c)) {
            exclude.append((RID)hit["rid"]);
            continue;
        }
        Vector3 pos = hit["position"];
        double along = p_from.distance_to(pos);
        if (along < 0.08 || len - along < 0.08) return false;
        if (r_pos) *r_pos = pos;
        if (r_normal) *r_normal = hit["normal"];
        return true;
    }
    return false;
}

// The tow thread (a pulley too - lowers and raises big things): once taut it pulls the body straight toward the
// spinneret, up and down included, at most Drag Speed. Reel (the tow line in and out): each tick it fires the line gets
// Reel Speed x tick shorter (in) or, with a negative speed, longer (out) - from 0.3 m up to Tow Range.
bool ProceduralMotionRig::reel(const Dictionary &p_props, double p_delta) {
    if (!tow_id.is_valid()) return false;
    // The line runs on every physics step of the time this tick covers (update_tow): paid out only on the step the
    // logic runs on, the body was held still on the steps in between.
    tow_reel_speed = (double)p_props.get("reel_speed", 1.0);
    tow_reel_time = MIN(MAX(tow_reel_time, -p_delta) + p_delta, 2.0 * p_delta + get_physics_process_delta_time());
    return true;
}

void ProceduralMotionRig::update_tow() {
    if (!tow_id.is_valid()) return;
    RigidBody3D *rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(tow_id));
    if (!rb || !rb->is_inside_tree()) {
        end_tow();
        return;
    }
    Transform3D xf = host->get_global_transform();
    Vector3 spin = xf.xform((Vector3)tow_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12)));
    Vector3 obj_now = rb->get_global_position();
    tow_yaw += rb->get_angular_velocity().y * get_physics_process_delta_time();
    Vector3 attach = obj_now + Basis(Vector3(0, 1, 0), tow_yaw).xform(tow_attach_local);
    // A pulley (over a branch, to lift something or let it down): when something fixed comes between the spinneret and
    // the body, the line runs over it from then on - the body is pulled toward that point (walking away lifts it; Reel
    // out lowers it at the reel speed) and the line's length is measured around it. It comes off once the straight line
    // is clear again.
    {
        Vector3 hp, hn;
        if (!tow_wrapped) {
            if (tow_line_blocked(spin, attach, rb, &hp, &hn)) {
                tow_wrapped = true;
                tow_pulley = hp + hn * 0.03;
                tow_length = MAX(tow_length, spin.distance_to(tow_pulley) + tow_pulley.distance_to(attach));  // no yank
            }
        } else if (!tow_line_blocked(spin, attach, rb, &hp, &hn)) {
            tow_wrapped = false;
        }
    }
    Vector3 over_at = tow_wrapped ? tow_pulley : spin;  // where the line leads the body
    double path =
            tow_wrapped ? spin.distance_to(tow_pulley) + tow_pulley.distance_to(attach) : spin.distance_to(attach);
    Vector3 to = over_at - attach;
    // The line does not stretch: a body that cannot follow (stuck at the pulley, caught on something) lets the line out
    // instead of storing the creature's whole walk-away - else reeling out does nothing for seconds.
    Vector3 dir = to.length() > 1e-4 ? to.normalized() : Vector3();
    double along = rb->get_linear_velocity().dot(dir);  // toward where the line leads (+)
    if (Math::abs(along) < 0.05)
        tow_length = MAX(tow_length, path - 0.3);  // stuck: not following, not falling away
                                                   // (a heavy sled crawling along is still pulled)
    double dt = MAX(get_physics_process_delta_time(), 1e-4);
    double paid_out = 0.0;
    if (tow_reel_time > 1e-6) {
        const double before = tow_length;
        const double far = MAX((double)tow_settings.get("tow_range", 6.0), 0.3);
        tow_length = CLAMP(tow_length - tow_reel_speed * dt, 0.3, far);
        paid_out = tow_length - before;
        tow_reel_time -= dt;  // a tick of 1.5 steps: the half step too much is taken off the next tick
    }
    double payout = MAX(paid_out, 0.0) / dt;  // how fast the line is being let out (Reel out)
    // Let out no faster than the load takes it: right under the pulley the path barely grows as the body starts down,
    // and line paid out into slack let it fall free.
    if (paid_out > 0.0) tow_length = MIN(tow_length, path + 0.02);
    double over = path - tow_length;
    // Let down, not dropped: on a line that is (nearly)
    // taut the body moves away from where the line leads no faster than the line is let out.
    if (over <= 0.0 && over > -0.05 && along < -payout) {
        rb->set_linear_velocity(rb->get_linear_velocity() + dir * (-payout - along));
    }
    // Over a pulley, a body hanging below it sinks no faster than the line is let out: right beside the pulley the line
    // runs nearly level, so the line's own length barely holds the first part of the drop (the box fell at 2.2 m/s).
    if (tow_wrapped && payout > 0.0 && over > -0.05 && obj_now.y < tow_pulley.y) {
        Vector3 lv = rb->get_linear_velocity();
        if (lv.y < -(payout + 0.1)) rb->set_linear_velocity(Vector3(lv.x, -(payout + 0.1), lv.z));
    }
    if (over > 0.0) {
        double max_v = MAX((double)tow_settings.get("drag_speed", 2.5), 0.0);
        Vector3 v = to.normalized() * MIN(max_v, over / 0.15);
        // Never forced down faster than it already falls (gravity lowers it): a line driving a body into the ground
        // every tick, a boulder on top, pushes a leaf through the floor.
        v.y = MAX(v.y, rb->get_linear_velocity().y);
        rb->set_linear_velocity(v);
        // Turned by the pull: a line held off-centre swings the body round about world up until its hold trails
        // straight toward the creature.
        Vector3 off = attach - obj_now;
        Vector3 want = over_at - obj_now;
        off.y = 0.0;
        want.y = 0.0;
        if (off.length() > 0.05 && want.length() > 0.05) {
            double err = Math::atan2(off.cross(want).y, off.dot(want));
            double w = CLAMP(err / 0.3, -3.0, 3.0) * MIN(1.0, over / 0.05);
            Vector3 av = rb->get_angular_velocity();
            rb->set_angular_velocity(Vector3(av.x, w, av.z));
        }
    }
    // A sled (a boulder on a towed leaf): what rests on the
    // towed body moves with it, sideways, every tick (a heavy rider's friction otherwise pins a light sled; and a rider
    // left to itself slid on when the line went slack).
    // Riders keep their place on the sled (sideways): a load's friction otherwise either pins a light sled or, matched
    // only in speed, slides off it as the sled is slowed by the ground under the load.
    TypedArray<Node3D> touching = rb->get_colliding_bodies();
    for (int i = 0; i < touching.size(); i++) {
        RigidBody3D *r = Object::cast_to<RigidBody3D>(Object::cast_to<Object>(touching[i]));
        if (!r || r->is_freeze_enabled() || r->get_global_position().y <= obj_now.y) continue;
        int64_t key = (int64_t)r->get_instance_id();
        if (!tow_riders.has(key))
            tow_riders[key] = Basis(Vector3(0, 1, 0), -tow_yaw).xform(r->get_global_position() - obj_now);
    }
    // ... and turn with it (a rock kept at a fixed world offset ground against a leaf turning into the pull and stalled
    // it).
    Basis turn(Vector3(0, 1, 0), tow_yaw);
    Vector3 sled_v = rb->get_linear_velocity();
    Array keys = tow_riders.keys();
    for (int i = 0; i < keys.size(); i++) {
        RigidBody3D *r = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(ObjectID((uint64_t)(int64_t)keys[i])));
        Vector3 off = turn.xform((Vector3)tow_riders[keys[i]]);
        if (!r || !r->is_inside_tree() || r->is_freeze_enabled() ||
                r->get_global_position().distance_to(obj_now + off) > 0.5) {
            tow_riders.erase(keys[i]);  // gone, picked up, or knocked off
            continue;
        }
        Vector3 p = r->get_global_position();
        r->set_global_position(Vector3(obj_now.x + off.x, p.y, obj_now.z + off.z));
        r->set_linear_velocity(Vector3(sled_v.x, r->get_linear_velocity().y, sled_v.z));
        Vector3 rav = r->get_angular_velocity();
        r->set_angular_velocity(Vector3(rav.x, rb->get_angular_velocity().y, rav.z));
    }
    if (!tow_line) {
        tow_line = memnew(MeshInstance3D);
        tow_line->set_name("TowThread");
        Ref<ImmediateMesh> im;
        im.instantiate();
        tow_line->set_mesh(im);
        Ref<StandardMaterial3D> mat;
        mat.instantiate();
        mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
        mat->set_albedo(Color(0.95, 0.95, 0.92, 1.0));
        tow_line->set_material_override(mat);
        host->add_child(tow_line, false, Node::INTERNAL_MODE_BACK);
        tow_line->set_as_top_level(true);
    }
    Ref<ImmediateMesh> im = tow_line->get_mesh();
    im->clear_surfaces();
    // A rope, not a stick: 16 segments; slack, it sags by as much as a line of tow_length hanging between its two ends
    // would. It rests on what is under it: each point is looked for from the straight line above it down to where it
    // hangs (looking only a little above each point lets a deep sag run through the floor and objects).
    double slack = MAX(tow_length - path, 0.0);
    std::vector<Vector3> pts;
    auto hang = [&](const Vector3 &a, const Vector3 &b, double share, int segs, bool first) {
        double span = a.distance_to(b);
        double sl = slack * share;
        double sag = sl > 0.0 ? 0.5 * Math::sqrt(sl * (2.0 * span + sl)) : 0.0;
        for (int k = first ? 0 : 1; k <= segs; k++) {
            double u = (double)k / segs;
            Vector3 chord = a.lerp(b, u);
            Vector3 p = chord - Vector3(0, 1, 0) * sag * 4.0 * u * (1.0 - u);
            if (k > 0 && k < segs) {
                Vector3 hp, hn;
                if (cast_ray(chord + Vector3(0, 0.05, 0), p - Vector3(0, 0.02, 0), &hp, &hn)) p = hp + hn * 0.012;
            }
            pts.push_back(p);
        }
    };
    if (tow_wrapped) {
        double l1 = spin.distance_to(tow_pulley), l2 = tow_pulley.distance_to(attach);
        hang(spin, tow_pulley, l1 / MAX(l1 + l2, 1e-4), 8, true);
        hang(tow_pulley, attach, l2 / MAX(l1 + l2, 1e-4), 8, false);
    } else {
        hang(spin, attach, 1.0, 16, true);
    }
    // Drawn as a thin four-sided tube, Thread Radius thick.
    double r = MAX((double)tow_settings.get("thread_radius", 0.004), 0.0005);
    im->surface_begin(Mesh::PRIMITIVE_TRIANGLES);
    for (int k = 0; k + 1 < (int)pts.size(); k++) {
        Vector3 a = pts[k], b = pts[k + 1];
        Vector3 d = b - a;
        if (d.length() < 1e-5) continue;
        d.normalize();
        Vector3 e1 = d.cross(Math::abs(d.y) < 0.95 ? Vector3(0, 1, 0) : Vector3(1, 0, 0)).normalized() * r;
        Vector3 e2 = d.cross(e1).normalized() * r;
        Vector3 ring[4] = { e1, e2, -e1, -e2 };
        for (int q = 0; q < 4; q++) {
            Vector3 o0 = ring[q], o1 = ring[(q + 1) % 4];
            im->surface_add_vertex(a + o0);
            im->surface_add_vertex(b + o0);
            im->surface_add_vertex(b + o1);
            im->surface_add_vertex(a + o0);
            im->surface_add_vertex(b + o1);
            im->surface_add_vertex(a + o1);
        }
    }
    im->surface_end();
    tow_line->set_global_transform(Transform3D());
    tow_line->set_visible(true);
}

void ProceduralMotionRig::end_hold() {
    for (Leg &l : legs) l.held = false;
    hold_mode = "";
    held_id = ObjectID();
}

bool ProceduralMotionRig::release(const Dictionary &p_props) {
    if (p_props.get("release_mode", "Drop").operator String() == "Tow Line") {
        if (!tow_id.is_valid()) return false;
        end_tow();  // the towed body keeps its own motion
        return true;
    }
    if (capture_phase == "close" || capture_phase == "hold") {  // a capture: open the legs and let go
        end_capture(true);
        return true;
    }
    if (hold_mode.is_empty()) return false;
    RigidBody3D *rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(held_id));
    if (rb && rb->is_inside_tree()) {
        if (PhysicsBody3D *self = Object::cast_to<PhysicsBody3D>(host)) self->remove_collision_exception_with(rb);
        rb->set_freeze_enabled(false);
        Basis b = host->get_global_basis().orthonormalized();
        Vector3 v = host_velocity();
        if (p_props.get("release_mode", "Drop").operator String() == "Throw" && hold_mode == "carry") {
            double speed = MAX((double)p_props.get("throw_speed", 6.0), 0.0);
            // Throw Arc: how much of the throw goes up (0 = flat; a low arc hits ground-level bugs).
            v += (b.get_column(2) + b.get_column(1) * MAX((double)p_props.get("throw_arc", 0.15), 0.0)).normalized() *
                    speed;
        }
        rb->set_linear_velocity(v);
        rb->set_angular_velocity(Vector3());
    }
    end_hold();
    return true;
}

// Capture (see the header): only while hanging nose-down on a line (not yet righting itself near the floor). The prey
// is the nearest Node3D of Capture Group within Capture Range of the hold point in front of the head; it is paused (its
// process mode disabled: its own logic and motion stop) and drawn in to the hold point while the legs close, and given
// back its process mode when let go. With nothing in reach the legs close on the air and open again after Capture Hold.
bool ProceduralMotionRig::capture(const Dictionary &p_props) {
    if (!ready_ok || legs.size() < 4) return false;
    if (capture_phase == "close" || capture_phase == "hold") {  // pressed again: open and let go
        end_capture(true);
        return true;
    }
    if (!capture_phase.is_empty() || action != "web" || web_up_k > 0.5) return false;
    capture_settings = p_props;
    int n = (int)legs.size();
    capture_rank.assign(n, 0);
    capture_ranks = 1;
    for (int i = 0; i < n; i++) {
        bool left = legs[i].home_local.x >= 0.0;
        for (int j = 0; j < n; j++) {
            if (j != i && (legs[j].home_local.x >= 0.0) == left && legs[j].home_local.z > legs[i].home_local.z + 0.01)
                capture_rank[i]++;
        }
        capture_ranks = MAX(capture_ranks, capture_rank[i] + 1);
    }
    double reach = 0.0, front = 0.0;
    for (const Leg &l : legs) {
        reach = MAX(reach, l.rest_reach);
        front = MAX(front, l.home_local.z);
    }
    capture_local = Vector3(0.0, 0.0, front * 0.5 + reach * MAX((double)p_props.get("capture_reach", 0.35), 0.0));
    capture_radius = MAX((double)p_props.get("prey_radius", 0.06), 0.01);
    capture_id = ObjectID();
    String group = p_props.get("capture_group", "fly");
    double range = MAX((double)p_props.get("capture_range", 0.9), 0.05);
    Vector3 at = host->get_global_transform().xform(capture_local);
    Node3D *best = nullptr;
    double best_d = range;
    TypedArray<Node> prey = group.is_empty() ? TypedArray<Node>() : host->get_tree()->get_nodes_in_group(group);
    for (int i = 0; i < prey.size(); i++) {
        Node3D *p = Object::cast_to<Node3D>(prey[i].operator Object *());
        if (!p || p == host || !p->is_inside_tree()) continue;
        double d = p->get_global_position().distance_to(at);
        if (d <= best_d) {
            best_d = d;
            best = p;
        }
    }
    if (best) {
        capture_id = best->get_instance_id();
        capture_from = best->get_global_position();
        capture_prey_mode = (int)best->get_process_mode();
        best->set_process_mode(Node::PROCESS_MODE_DISABLED);
    }
    capture_phase = "open";
    capture_t = 0.0;
    capture_hold_t = 0.0;
    return true;
}

void ProceduralMotionRig::end_capture(bool p_reopen) {
    Node3D *prey = Object::cast_to<Node3D>(ObjectDB::get_instance(capture_id));
    if (prey && prey->is_inside_tree()) prey->set_process_mode((Node::ProcessMode)capture_prey_mode);
    capture_id = ObjectID();
    capture_phase = p_reopen ? "reopen" : "";
    capture_t = 0.0;
}

void ProceduralMotionRig::capture_tick(double p_delta) {
    if (capture_phase.is_empty()) return;
    capture_t += p_delta;
    double open_t = MAX((double)capture_settings.get("open_time", 0.3), 0.05);
    double close_t = MAX((double)capture_settings.get("close_time", 0.25), 0.05);
    double stagger = MAX((double)capture_settings.get("capture_stagger", 0.08), 0.0);
    Node3D *prey = Object::cast_to<Node3D>(ObjectDB::get_instance(capture_id));
    if (capture_id.is_valid() && (!prey || !prey->is_inside_tree())) {  // gone (eaten, freed): nothing held
        capture_id = ObjectID();
        prey = nullptr;
    }
    Vector3 hold_at = host->get_global_transform().xform(capture_local);
    if (capture_phase == "open") {
        if (capture_t >= open_t) {
            capture_phase = "close";
            capture_t = 0.0;
            if (prey) capture_from = prey->get_global_position();
        }
    } else if (capture_phase == "close") {
        if (prey) prey->set_global_position(capture_from.lerp(hold_at, smoothstep01(0.0, close_t, capture_t)));
        if (capture_t >= close_t + stagger * (capture_ranks - 1)) {
            capture_phase = "hold";
            capture_t = 0.0;
        }
    } else if (capture_phase == "hold") {
        if (prey) {
            prey->set_global_position(hold_at);
        } else if (capture_t >= MAX((double)capture_settings.get("capture_hold", 0.5), 0.0)) {
            capture_phase = "reopen";  // closed on the air: open again
            capture_t = 0.0;
        }
    } else if (capture_phase == "reopen" && capture_t >= open_t * 2.0) {
        capture_phase = "";
    }
}

double ProceduralMotionRig::capture_leg(int p_leg, const Transform3D &p_xf, Vector3 *r_point) {
    const Leg &l = legs[p_leg];
    double reach = MAX(l.rest_reach, 0.05);
    double open_t = MAX((double)capture_settings.get("open_time", 0.3), 0.05);
    double close_t = MAX((double)capture_settings.get("close_time", 0.25), 0.05);
    double stagger = MAX((double)capture_settings.get("capture_stagger", 0.08), 0.0);
    int rank = p_leg < (int)capture_rank.size() ? capture_rank[p_leg] : 0;
    double rr = capture_ranks > 1 ? (double)rank / (double)(capture_ranks - 1) : 0.0;
    // Round the prey: each side's legs fan from above it (the front pair) to below it (the hind pair), on their own
    // side.
    double phi = Math::deg_to_rad(50.0) * (1.0 - 2.0 * rr);
    Vector3 d((l.home_local.x >= 0.0 ? 1.0 : -1.0) * Math::cos(phi), Math::sin(phi), 0.0);
    Vector3 open_p = capture_local + d * reach * 0.9 + Vector3(0.0, 0.0, reach * 0.15);  // flung wide, a little ahead
    Vector3 close_p = capture_local + d * capture_radius * 1.15 + Vector3(0.0, 0.0, capture_radius * 0.6 * (0.5 - rr));
    double k = 0.0, w = 1.0;  // k: open (0) .. closed (1); w: over the hanging pose
    if (capture_phase == "open") {
        w = smoothstep01(0.0, open_t, capture_t);
    } else if (capture_phase == "close") {
        k = smoothstep01(0.0, close_t, capture_t - rank * stagger);  // front pair first, the others following
    } else if (capture_phase == "hold") {
        k = 1.0;
    } else if (capture_phase == "reopen") {
        k = 1.0 - smoothstep01(0.0, open_t, capture_t);
        w = 1.0 - smoothstep01(open_t, open_t * 2.0, capture_t);
    }
    Vector3 p = p_xf.xform(open_p.lerp(close_p, k));
    Vector3 hip = hip_world(l);
    Vector3 to = p - hip;
    if (to.length() > l.chain_length * 0.97) p = hip + to.normalized() * l.chain_length * 0.97;
    *r_point = p;
    return w;
}

void ProceduralMotionRig::update_hold(double p_delta) {
    if (hold_mode.is_empty()) return;
    RigidBody3D *rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(held_id));
    if (!rb || !rb->is_inside_tree()) {
        end_hold();
        return;
    }
    Transform3D xf = host->get_global_transform();
    Basis b = xf.basis.orthonormalized();
    Vector3 up = b.get_column(1), fwd = b.get_column(2), side = b.get_column(0);
    double reach = 0.0;
    for (const Leg &l : legs) reach = MAX(reach, Vector2(l.home_local.x, l.home_local.z).length());
    Vector3 obj;
    if (hold_mode == "carry") {
        // Held still in front of the head, lifted by Carry Height, Carry Reach leg lengths out (higher and
        // further out, a carried thing clears a rim it is dropped over).
        Vector3 want = xf.origin +
                fwd * (reach * MAX((double)hold_settings.get("carry_reach", 0.55), 0.0) + hold_radius) +
                up * MAX((double)hold_settings.get("carry_height", 0.25), 0.0);
        obj = rb->get_global_position().lerp(want, MIN(1.0, p_delta * 12.0));
        rb->set_global_position(obj);
    } else {
        // Dragged: it keeps its place in front; it moves at Drag Speed at most (heavier things lag), gravity keeps its
        // fall.
        Vector3 want = xf.origin + b.xform(drag_local);
        obj = rb->get_global_position();
        Vector3 to = want - obj;
        to.y = 0.0;
        double max_v = MAX((double)hold_settings.get("drag_speed", 2.5), 0.0);
        Vector3 v = to / 0.15;
        if (v.length() > max_v) v = v.normalized() * max_v;
        rb->set_linear_velocity(Vector3(v.x, rb->get_linear_velocity().y, v.z));
        rb->set_angular_velocity(rb->get_angular_velocity() * 0.9);
        if (to.length() > MAX((double)hold_settings.get("grab_range", 0.7), 0.3) * 2.0) {  // stuck: let go
            release(Dictionary());
            return;
        }
    }
    // The front feet: on either side of a carried thing, on the near face of a dragged one.
    Vector3 to_host = xf.origin - obj;
    to_host = to_host - up * to_host.dot(up);
    to_host = to_host.length() > 1e-4 ? to_host.normalized() : -fwd;
    for (Leg &l : legs) {
        if (!l.held) continue;
        double s = l.home_local.x >= 0.0 ? 1.0 : -1.0;
        Vector3 p = hold_mode == "carry"
                ? obj + side * s * hold_radius * 0.95
                : obj + to_host * hold_radius * 0.85 + side * s * hold_radius * 0.55 + up * hold_radius * 0.3;
        l.planted = p;
        place_foot(l, p);
    }
}

// Draw Thread: a thin cylinder from the anchor to the
// spinneret while the creature is on its line; hidden otherwise. Thread Radius / Thread Color on the Web Hang brick.
void ProceduralMotionRig::update_thread() {
    bool on_line = (action == "web" || action == "web_land") && (bool)web_settings.get("draw_thread", true);
    if (!on_line) {
        if (thread) thread->set_visible(false);
        return;
    }
    if (!thread) {
        thread = memnew(MeshInstance3D);
        thread->set_name("WebThread");
        Ref<CylinderMesh> m;
        m.instantiate();
        m->set_height(1.0);
        m->set_radial_segments(6);
        m->set_rings(1);
        thread->set_mesh(m);
        host->add_child(thread, false, Node::INTERNAL_MODE_BACK);
        thread->set_as_top_level(true);
    }
    double r = MAX((double)web_settings.get("thread_radius", 0.004), 0.0005);
    Ref<CylinderMesh> m = thread->get_mesh();
    if (m.is_valid()) {
        m->set_top_radius(r);
        m->set_bottom_radius(r);
        Ref<StandardMaterial3D> mat = m->surface_get_material(0);
        if (mat.is_null()) {
            mat.instantiate();
            mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
            m->surface_set_material(0, mat);
        }
        mat->set_albedo((Color)web_settings.get("thread_color", Color(0.92, 0.92, 0.95, 1.0)));
    }
    Vector3 spin_off = web_settings.get("spinneret_offset", Vector3(0, 0.05, -0.12));
    Vector3 from = host->get_global_transform().xform(spin_off);
    Vector3 d = web_anchor - from;
    double len = d.length();
    if (len < 1e-4) {
        thread->set_visible(false);
        return;
    }
    Vector3 y = d / len;
    Vector3 x = y.cross(Math::abs(y.y) < 0.99 ? Vector3(0, 1, 0) : Vector3(1, 0, 0)).normalized();
    Vector3 z = x.cross(y);
    thread->set_global_transform(Transform3D(Basis(x, y * len, z), from + d * 0.5));
    thread->set_visible(true);
}

// Web Control: on the line, Hold stops paying it out, Lower lets it out again (down to the floor),
// Climb reels back up toward the anchor, Cut lets go (the creature falls with its swing), Swing pushes the pendulum
// (swing_direction: x = right, z = forward, in the heading the creature hung from).
void ProceduralMotionRig::web_control(const Dictionary &p_props, double p_delta) {
    if (action != "web") return;
    String cmd = p_props.get("web_command", "Hold");
    if (cmd == "Hold")
        web_mode = "hold";
    else if (cmd == "Lower")
        web_mode = "lower";
    else if (cmd == "Climb")
        web_mode = "climb";
    else if (cmd == "Swing") {
        Vector3 dir = p_props.get("swing_direction", Vector3(0, 0, 1));
        Vector3 f = Vector3(web_back.x, 0.0, web_back.z);
        f = f.length() > 1e-4 ? f.normalized() : Vector3(0, 0, 1);
        Vector3 r = f.cross(Vector3(0, 1, 0));
        Vector3 w = r * dir.x + f * dir.z;
        double strength = MAX((double)p_props.get("swing_strength", web_swing), 0.0);
        // One push per press: a held direction pushes for Push Time, then nothing until it is released or the
        // direction changes - height comes from rocking in time with the swing. Two inputs held the same tick (a key
        // and a stick) push once.
        int64_t frame = (int64_t)Engine::get_singleton()->get_physics_frames();
        if (frame == web_push_frame && dir == web_push_dir) return;
        if (frame - web_push_frame > tick_frames || dir != web_push_dir) web_push_t = 0.0;
        web_push_frame = frame;
        web_push_dir = dir;
        // Counted once per physics step, so a faster logic tick still covers the whole step.
        const double dt = MAX(p_delta, 1.0 / MAX((double)Engine::get_singleton()->get_physics_ticks_per_second(), 1.0));
        web_push_t += dt;
        if (web_push_t > MAX((double)p_props.get("push_time", 0.35), 0.0)) return;
        // Pumping, like a child on a swing: push hard while already swinging that way, lightly against it.
        Vector2 push(w.z, w.x);
        double with = web_sway_v.dot(push) >= 0.0 ? 1.0 : 0.25;
        web_sway_v += push * strength * with * dt;
    } else if (cmd == "Cut") {
        // Let go: the body keeps the pendulum's speed and falls (the air pose and landing take over).
        Vector3 v = Vector3(web_sway_v.y, 0.0, web_sway_v.x) * web_length;
        if (CharacterBody3D *cb = Object::cast_to<CharacterBody3D>(host)) cb->set_velocity(v);
        action = "air";
        takeoff = host->get_global_position();
        host->set_meta("_gdlink_force_air", true);
        act_t = 0.0;
        air_peak_up = 0.0;
        air_fall_speed = 0.0;
        crouch_total = MAX(crouch, 0.0);
        for (Leg &l : legs) l.stepping = false;
    }
}
