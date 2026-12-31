#include "character_rules.hpp"
#include "openbl/formats/bsp.hpp"
#include "openbl/sim/damage.hpp"
#include "openbl/sim/feeding.hpp"
#include "openbl/sim/player.hpp"
#include "openbl/sim/reactions.hpp"
#include "openbl/sim/world.hpp"

#include <doctest/doctest.h>

using namespace openbl;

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
