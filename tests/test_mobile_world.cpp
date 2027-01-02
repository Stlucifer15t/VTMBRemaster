#include "character_rules.hpp"
#include "openbl/formats/bsp.hpp"
#include "openbl/formats/mdl.hpp"
#include "openbl/formats/vpk.hpp"
#include "openbl/game/npc_walk.hpp"
#include "openbl/vfs/game_filesystem.hpp"
#include "test_support.hpp"
#include "openbl/game/player_body.hpp"
#include "openbl/render/sprite_renderer.hpp"
#include "openbl/render/world_renderer.hpp"
#include "openbl/sim/damage.hpp"
#include "openbl/sim/feeding.hpp"
#include "openbl/sim/perception.hpp"
#include "openbl/sim/player.hpp"
#include "openbl/sim/reactions.hpp"
#include "openbl/sim/world.hpp"

#include <doctest/doctest.h>

#include <cstring>

using namespace openbl;

namespace {
// One leaf with a solid floor and a water brush like Santa Monica's sewer.
formats::BspFile pool(float depth, bool ledge = false) {
    formats::BspFile bsp;
    bsp.models.emplace_back();
    bsp.nodes.push_back({0, {-1, -1}});
    bsp.leafs.emplace_back().num_leaf_brushes = 2;
    bsp.leaf_brushes = {0, 1};
    auto box = [&](float bottom, float top, int contents) {
        bsp.brushes.push_back({static_cast<int>(bsp.brush_sides.size()), 6, contents});
        for (int axis = 0; axis < 3; ++axis) {
            for (float sign : {-1.f, 1.f}) {
                formats::Vec3 normal{};
                normal[axis] = sign;
                bsp.brush_sides.push_back({static_cast<std::uint16_t>(bsp.planes.size())});
                bsp.planes.push_back({normal, axis == 2 ? (sign > 0 ? top : -bottom) : 512.f, axis});
            }
        }
    };
    box(-64, 0, sim::contents::Solid);
    box(0, depth, sim::contents::Water);
    if (ledge) {
        // Near edge 20 units ahead, 40 units above the bottom.
        const auto first = bsp.planes.size();
        box(0, 40, sim::contents::Solid);
        bsp.planes[first].dist = -20;
        bsp.leaf_brushes.push_back(2);
        ++bsp.leafs.front().num_leaf_brushes;
    }
    return bsp;
}
} // namespace

TEST_CASE("Mobile world: world lighting is selected anew for each draw view") {
    using V = render::WorldView;
    render::WorldDrawSettings view;
    CHECK(view.allows_static_batches(V::Main, 1));
    CHECK(view.allows_static_batches(V::Water, 1));
    CHECK_FALSE(view.allows_static_batches(V::Other, 1)); // Monitor, editor or cubemap.
    for (unsigned samples : {2u, 4u, 8u}) {
        CHECK_FALSE(view.allows_static_batches(V::Main, samples));
        CHECK_FALSE(view.allows_static_batches(V::Water, samples));
    }
    view.skybox = true;
    CHECK_FALSE(view.allows_static_batches(V::Main, 1));
    CHECK_FALSE(view.allows_static_batches(V::Water, 1));
    view.skybox = false;
    view.fog.feeding = render::Fog::Feeding::Grey;
    CHECK_FALSE(view.allows_static_batches(V::Main, 1));
    view.fog = {};
    render::GlassView glass;
    view.glass = &glass;
    CHECK_FALSE(view.allows_static_batches(V::Main, 1));
    view.glass = nullptr;

    render::DynamicLights effects;
    std::vector<render::DynamicLight> lights;
    view.dynamic_lights = &lights;
    CHECK(view.allows_static_batches(V::Main, 1));
    effects.add({10, 20, 30}, 255, 192, 64, 1, 100, 0.05f, 0, 2, render::kMuzzleFlashLightKey);
    lights = effects.at(2, {}, render::DynamicLights::Lit::World);
    REQUIRE(lights.size() == 1);
    CHECK(view.has_dynamic_lights());
    CHECK_FALSE(view.allows_static_batches(V::Water, 1));
    std::array<float, 4 * 9 * 4> lamps{};
    view.lamp_shadows = &lamps;
    CHECK_FALSE(view.allows_static_batches(V::Main, 1));
    lights = effects.at(2.1f, {}, render::DynamicLights::Lit::World);
    REQUIRE(lights.empty());
    CHECK_FALSE(view.has_dynamic_lights());
    CHECK_FALSE(view.allows_static_batches(V::Main, 1)); // A supplied lamp table always takes precedence.
    CHECK_FALSE(view.allows_static_batches(V::Water, 1));
    view.lamp_shadows = nullptr;
    CHECK(view.allows_static_batches(V::Main, 1));
    CHECK(view.allows_static_batches(V::Water, 1));
}

TEST_CASE("Mobile world: flat lighting bounds include neighbouring luxels and fail closed for uncertain surfaces") {
    struct Vertex {
        float position[3], lightmap_uv[2], bump_step = 0;
    };
    const Vertex a{{0, 0, 0}, {.25f, .25f}}, b{{32, 16, 0}, {.375f, .25f}}, c{{-16, 16, 32}, {.25f, .50f}};
    const formats::Vec3 lo{-16, 0, 0}, hi{32, 16, 32};
    std::array<render::DynamicLight, 3> lights{};
    for (auto& light : lights) {
        light.radius = 80;
        light.origin = {800, 800, 100};
    }
    render::WorldLightBounds bounds;
    CHECK_FALSE(bounds.outside_lights(lo, hi, lights));
    bounds.include(a, b, c, 16, 8); // Both edges are two luxels long.
    CHECK(bounds.outside_lights(lo, hi, lights));
    for (auto& light : lights) {
        light.origin = {0, 0, 0};
        CHECK_FALSE(bounds.outside_lights(lo, hi, lights));
        // In reach of a corner of the filtering footprint, outside the
        // triangle's ordinary box plus the radius.
        light.origin = {hi[0] + light.radius + 22, 16, 0};
        CHECK_FALSE(bounds.outside_lights(lo, hi, lights));
        light.origin = {-800, 0, 0};
        CHECK(bounds.outside_lights(lo, hi, lights));
    }
    auto different = c;
    different.bump_step = .125f;
    auto mixed = bounds;
    mixed.include(a, b, different, 16, 8);
    CHECK_FALSE(mixed.outside_lights(lo, hi, lights));
    bounds.include(a, b, b, 16, 8); // A collapsed UV never proves a light absent.
    CHECK_FALSE(bounds.outside_lights(lo, hi, lights));
}

TEST_CASE("Mobile world: a sprite's frustum bounds include rotated corners and off-centre pivots") {
    CHECK(render::sprite_reach(6, 8, 1, {.5f, .5f}) >= 5);
    CHECK(render::sprite_reach(6, 8, -2, {1, 0}) >= 20);
    CHECK(render::sprite_reach(6, 8, 1, {-1, 1}) >= std::hypot(12.f, 8.f));
    formats::BspFile bsp;
    formats::ViewVisibility visibility(bsp);
    const std::array<float, 4> reflected{0, 0, 1, -10};
    visibility.update({}, {}, &reflected);
    const float r = render::sprite_reach(6, 8, 1, {0, 0});
    CHECK(visibility.object({}, {-r, -r, -r}, {r, r, r}));
    CHECK_FALSE(visibility.object({}, {-r, -r, -r - 1}, {r, r, r - 1}));
}

TEST_CASE("Mobile world: special surfaces keep the original pipeline") {
    render::RenderMaterial material;
    material.alpha_test = true; // A single-sided cut-out still tests its alpha.
    CHECK(render::static_world_material(material));
    using M = render::RenderMaterial;
    for (auto flag : {&M::no_cull, &M::translucent, &M::additive, &M::decal, &M::glass, &M::glass_only,
                      &M::water, &M::painted_water, &M::camera_feed, &M::text_console}) {
        material.*flag = true;
        CHECK_FALSE(render::static_world_material(material));
        material.*flag = false;
    }
}

TEST_CASE("Mobile world: stealth light keeps faint contributions, styles and brush occlusion") {
    auto bsp = pool(0);
    bsp.leafs.front().cluster = 0;
    formats::BspWorldLight surface;
    surface.cluster = 0;
    surface.type = formats::BspLightType::Surface;
    surface.origin = {0, 0, 10};
    surface.normal = {0, 0, -1};
    surface.intensity = {64, 64, 64};
    bsp.world_lights.push_back(surface);
    surface.normal = {0, 0, 1}; // Faces away.
    bsp.world_lights.push_back(surface);
    surface.origin[2] = -6; // Faces the player, through the solid floor.
    bsp.world_lights.push_back(surface);

    formats::BspWorldLight spot;
    spot.cluster = 0;
    spot.style = 1;
    spot.type = formats::BspLightType::Spot;
    spot.origin = {0, 0, 10};
    spot.intensity = {0.001f, 0.001f, 0.001f};
    spot.constant_attn = 1;
    spot.normal = {0.8f, 0, -0.6f}; // Halfway along the cone ramp.
    spot.stopdot = 0.8f;
    spot.stopdot2 = 0.4f;
    spot.exponent = 2;
    bsp.world_lights.push_back(spot);
    spot.stopdot2 = 0.6f; // Exactly on the dark edge.
    bsp.world_lights.push_back(spot);

    const sim::World world(bsp);
    std::array<float, 2> styles{1, 0};
    const auto reading = [&] { return sim::light_at(world, {0, 0, 2}, styles); };
    CHECK(reading() == doctest::Approx(1.0f));
    styles = {0, 1};
    CHECK(reading() == doctest::Approx(0.00025f).epsilon(1e-8));
    styles = {0, 0};
    CHECK(reading() == 0.0f);
    styles = {0.5f, 1};
    CHECK(reading() == doctest::Approx(0.50025f).epsilon(1e-6));
}

TEST_CASE("Mobile world: pedestrians commit to a clear side and pass without overlapping") {
    test::TempDir tmp;
    std::filesystem::create_directories(tmp.path() / "Vampire");
    formats::write_vpk(tmp.path() / "Vampire" / "pack000.vpk", {});
    const vfs::GameFileSystem fs(tmp.path());
    for (float dt : {.05f, .1f, .16f}) for (bool both : {false, true}) for (float lane : {0.f, 12.f, -12.f}) {
        CAPTURE(dt);
        CAPTURE(both);
        CAPTURE(lane);
        auto bsp = pool(0);
        bsp.entity_pairs = formats::parse_bsp_entity_pairs(R"(
            { "classname" "worldspawn" }
            { "classname" "npc_VPedestrian" "origin" "-28 0 1" }
            { "classname" "npc_VPedestrian" "origin" "28 0 1" "angles" "0 180 0" }
        )");
        sim::World world(bsp);
        world.start();
        game::NpcActions actions(fs);
        game::NpcWalk a, b;
        auto& left = *world.entity(1);
        auto& right = *world.entity(2);
        right.place(world, {28, lane, 1}, 180);
        bool avoided = false, arrived = false, returned = !both;
        for (int i = 0; i * dt < 16.f && !(arrived && returned); ++i) {
            const float t = i * dt;
            auto step = [&](sim::Entity& npc, game::NpcWalk& walk, float x) {
                const auto result = game::npc_walk_to(world, actions, nullptr, npc, walk, {x, 0, 1},
                                                       "ACT_WALK", 2.f, t, dt);
                REQUIRE(result.has_value());
                return result.value();
            };
            if (!arrived) arrived = step(left, a, 100);
            if (!returned) returned = step(right, b, -100);
            avoided |= a.pass_exit.has_value();
            const auto p = left.position(), q = right.position();
            CHECK(std::max(std::abs(p[0] - q[0]), std::abs(p[1] - q[1])) >= 25.99f);
        }
        CHECK(avoided);
        CHECK(arrived);
        CHECK(returned);
    }
}

TEST_CASE("Mobile world: a loose prop overlapping a crouched player cannot trap them or mask the floor") {
    // A small box at ankle height, like the thrown toolbox in the Ocean
    // House music room. Use only a synthetic model header for its box.
    test::TempDir tmp;
    const auto game = tmp.path() / "Vampire";
    std::filesystem::create_directories(game);
    formats::write_vpk(game / "pack000.vpk", {});
    std::vector<std::byte> mdl(0x1a8);
    const auto size = static_cast<std::uint32_t>(mdl.size());
    const float bounds[]{-8, -8, 0, 8, 8, 9};
    std::memcpy(mdl.data(), "IDST", 4);
    std::memcpy(mdl.data() + 4, &formats::kMdlVersion, 4);
    std::memcpy(mdl.data() + 0x8c, &size, 4);
    std::memcpy(mdl.data() + 0xb4, bounds, sizeof(bounds));
    test::write_raw(game / "models/loose.mdl", mdl);
    const vfs::GameFileSystem fs(tmp.path());
    for (const float dt : {1.f / 60, 1.f / 30, .1f}) {
        CAPTURE(dt);
        auto bsp = pool(0);
        bsp.entity_pairs = formats::parse_bsp_entity_pairs(R"(
            { "classname" "worldspawn" }
            { "classname" "prop_physics" "origin" "-14 0 1" "model" "models/loose.mdl" "solid" "2" "spawnflags" "1" }
        )");
        sim::World world(bsp);
        world.start();
        auto& p = world.spawn_player();
        REQUIRE(p.teleport(world, {0, 0, 1}));
        sim::UserCommand cmd;
        cmd.crouch = true;
        for (float t = 0; t < .65f; t += dt) p.move(world, cmd, dt);
        REQUIRE(p.crouched());
        const auto start = p.feet();
        REQUIRE(world.load_prop_collision(fs) == 1);
        sim::PhysicsShape shape;
        shape.mass = 20;
        shape.extent = {16, 16, 9};
        shape.points = {{-8, -8, 0}, {8, 8, 9}};
        world.physics().add(world, 1, shape);
        const auto blocked = [&](auto from, auto to, sim::World::Overlap mode) {
            return world.trace(from, to, p.mins(), p.maxs(), sim::contents::PlayerSolid, p.id(), sim::kNoEntity, mode);
        };
        using Mode = sim::World::Overlap;
        REQUIRE(blocked(start, start, Mode::Block).all_solid);
        world.physics().set_frozen(1, true);
        CHECK(blocked(start, start, Mode::LeaveLooseProps).all_solid);
        world.physics().set_frozen(1, false);
        CHECK(blocked(start, start, Mode::Block).all_solid); // Placement still sees it.
        cmd.crouch = false;
        cmd.forward = 1;
        for (float t = 0; t < .7f; t += dt) {
            p.move(world, cmd, dt);
            CHECK(p.on_ground());
            CHECK(p.feet()[2] == doctest::Approx(start[2]));
        }
        CHECK(p.feet()[0] > 30);
        const auto back = blocked(p.feet(), start, Mode::LeaveLooseProps);
        CHECK_FALSE(back.start_solid);
        CHECK(back.entity == 1); // Solid again as soon as the hull is clear.
        CHECK(back.fraction < 1);
        shape.mass = sim::PhysicsProps::kShoveMass;
        world.physics().add(world, 1, shape);
        CHECK(blocked(start, start, Mode::LeaveLooseProps).all_solid);
    }
}

TEST_CASE("Mobile world: crouching in shallow sewer water keeps ground movement and jump") {
    const auto bsp = pool(20);
    for (float dt : {1.f / 60, .05f, .1f}) {
        sim::World w(bsp);
        auto& player = w.spawn_player();
        REQUIRE(player.teleport(w, {0, 0, 1}));
        sim::UserCommand cmd;
        player.move(w, cmd, dt);
        REQUIRE(player.water_level() == 1);
        cmd.crouch = true;
        for (float t = 0; t < .65f; t += dt) player.move(w, cmd, dt);
        REQUIRE(player.crouched());
        CHECK(player.water_level() == 1);
        cmd.crouch = false;
        cmd.forward = 1;
        cmd.pitch = -40;
        for (float t = 0; t < .5f; t += dt) player.move(w, cmd, dt);
        CHECK(player.feet()[0] > 10);
        CHECK(player.feet()[2] < 1);
        CHECK(player.on_ground());
        CHECK(player.water_level() == 1);
        cmd.jump = true;
        player.move(w, cmd, dt);
        CHECK(player.jumping());
        CHECK(player.velocity()[2] > 0);
    }
}

TEST_CASE("Mobile world: deep water still supports swimming, sinking and a dry exit") {
    const auto bsp = pool(96);
    sim::World w(bsp);
    auto& player = w.spawn_player();
    REQUIRE(player.teleport(w, {0, 0, 1}));
    sim::UserCommand cmd;
    player.move(w, cmd, .05f);
    REQUIRE(player.water_level() == 3);
    cmd.jump = true;
    for (int i = 0; i < 6; ++i) player.move(w, cmd, .05f);
    const auto z = player.feet()[2];
    CHECK(z > 20);
    cmd.jump = false;
    for (int i = 0; i < 20; ++i) player.move(w, cmd, .05f);
    CHECK(player.feet()[2] < z);
    REQUIRE(player.teleport(w, {0, 0, 120}));
    player.move(w, cmd, .05f);
    CHECK(player.water_level() == 0);
    CHECK(player.velocity()[2] < 0);
}

TEST_CASE("Mobile world: sustained swimming never turns into falling or a landing pose") {
    game::BodyAnimator body;
    CHECK(body.update({0, 0, -350}, 0, false, false, false, 90, 0, .4f).sequence == "falling");
    for (int i = 0; i < 20; ++i) {
        CHECK(body.update({100, 0, 0}, 0, false, false, false, 90, 190, .1f, 2).sequence == "swim");
    }
    CHECK(body.update({}, 0, false, false, false, 90, 0, .1f, 3).sequence == "treadwater");
    CHECK(body.update({}, 0, true, false, false, 90, 0, .1f, 1).sequence == "idle01");
}

TEST_CASE("Mobile world: a swimmer facing a ledge climbs only on forward input") {
    const auto bsp = pool(39, true);
    sim::World w(bsp);
    auto& player = w.spawn_player();
    REQUIRE(player.teleport(w, {0, 0, 1}));
    sim::UserCommand cmd;
    for (int i = 0; i < 12; ++i) player.move(w, cmd, .05f);
    CHECK(player.water_level() == 2);
    CHECK(player.on_ground());
    CHECK(player.feet()[2] < 1);
    cmd.forward = 1;
    for (int i = 0; i < 20; ++i) player.move(w, cmd, .05f);
    CHECK(player.feet()[0] > 20);
    CHECK(player.feet()[2] >= 40);
    CHECK(player.water_level() == 0);
    CHECK(player.on_ground());
}

TEST_CASE("Mobile world: a full rat and a full pedestrian, only the civilian costs Humanity") {
    auto rules = test::character_rules();
    rules.stats.front().stats.push_back(test::stat_def("Max_Health", 100, 1, 100));
    formats::CharTemplate rat;
    rat.template_name = "Rat";
    rat.attributes = {{"Max_Health", "1"}, {"BloodPool", "1"}};
    formats::CharTemplate citizen;
    citizen.template_name = "NPCGeneric";
    citizen.attributes = {{"Max_Health", "24"}, {"BloodPool", "6"}};
    rules.templates.push_back(rat);
    rules.templates.push_back(citizen);
    formats::BspFile bsp;
    bsp.entity_pairs = formats::parse_bsp_entity_pairs(R"(
        { "classname" "worldspawn" "safearea" "1" }
        { "classname" "npc_VRat" "stattemplate" "Rat" }
        { "classname" "npc_VPedestrian" "stattemplate" "NPCGeneric" }
    )");
    sim::World w(bsp);
    w.set_rules(&rules);
    w.start();
    auto& player = w.spawn_player();
    auto& me = *player.character();
    me.set("BloodPool", 2);
    REQUIRE(w.character(1));
    REQUIRE(w.character(2));
    CHECK(sim::hit_points(*w.character(1)) == 1);
    CHECK(w.character(1)->feed_capacity() == 1);
    CHECK_FALSE(sim::innocent(w, 1));
    CHECK(sim::innocent(w, 2));
    std::mt19937 rng(1);
    REQUIRE(sim::attempt_feed(w, player, 1, false, rng) == sim::FeedAttempt::Fed);
    w.advance(0.7);
    CHECK(sim::dead(*w.character(1)));
    CHECK(me.current("BloodPool") == 3);
    CHECK(me.current("Humanity") == 7);
    auto& npc = *w.character(2);
    CHECK(sim::hit_points(npc) == 24);
    CHECK(npc.feed_capacity() == 6);
    npc.add("BloodPool", -2);
    CHECK(npc.feed_capacity() == 6);
    formats::KvNode saved;
    npc.save_state(saved);
    auto restored = sim::Character::from_template(rules, "NPCGeneric", 1);
    restored.load_state(saved);
    CHECK(restored.current("BloodPool") == 4);
    CHECK(restored.feed_capacity() == 6);
    REQUIRE(w.kill_npc(2, player.id()));
    CHECK(me.current("Humanity") == 6);
}

TEST_CASE("Mobile world: class lookup keeps spawn order, wildcards, name priority and removals") {
    formats::BspFile bsp;
    bsp.entity_pairs = formats::parse_bsp_entity_pairs(R"(
        { "classname" "worldspawn" }
        { "classname" "info_target" }
        { "classname" "info_null" "targetname" "info_target" }
    )");
    sim::World w(bsp);
    CHECK(w.find("info_target") == std::vector<sim::EntityId>{2});
    CHECK(w.find_by_class("INFO_TARGET") == std::vector<sim::EntityId>{1});
    const auto id = w.create({{"classname", "info_target"}});
    CHECK(w.find_by_class("info_*") == std::vector<sim::EntityId>{1, 2, id});
    CHECK(w.find_by_class("info_target") == std::vector<sim::EntityId>{1, id});
    w.remove(1);
    CHECK(w.find_by_class("info_target") == std::vector<sim::EntityId>{id});
    CHECK(w.find_by_class("").empty());
}
