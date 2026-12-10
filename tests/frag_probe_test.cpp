#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "ammo_effect.h"
#include "avatar.h"
#include "cata_catch.h"
#include "explosion.h"
#include "map.h"
#include "map_helpers.h"
#include "monster.h"
#include "player_helpers.h"
#include "point.h"
#include "type_id.h"

static const ammo_effect_str_id ammo_effect_AFS_COILER_FRAG( "AFS_COILER_FRAG" );
static const ammo_effect_str_id ammo_effect_AFS_COILER_HE( "AFS_COILER_HE" );
static const ammo_effect_str_id ammo_effect_EXPLOSIVE_20x66( "EXPLOSIVE_20x66" );
static const ammo_effect_str_id ammo_effect_EXPLOSIVE_20x66_HANDMADE( "EXPLOSIVE_20x66_HANDMADE" );
static const ammo_effect_str_id ammo_effect_FRAG_20x66( "FRAG_20x66" );
static const ammo_effect_str_id ammo_effect_FRAG_20x66_HANDMADE( "FRAG_20x66_HANDMADE" );

static const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );

namespace
{
struct probe_variant {
    std::string name;
    explosion_data ex;
};

struct probe_target {
    std::string id;
    int base_hp;
};
} // namespace

// Damage a lone target takes from one explosion at each distance from the epicentre, over
// many trials.  Writes one tab-separated row per variant, target and distance to `path`.
static void run_probe( const std::vector<probe_variant> &variants,
                       const std::vector<probe_target> &targets, int max_dist, int trials,
                       const std::string &path )
{
    constexpr int big_hp = 1000000;
    std::ofstream out( path );
    out << "variant\tpower\tdistance_factor\tcasing_g\tfragment_g\ttarget\tdistance\ttrials"
        "\tmean\tmedian\tp90\tmax\tkill_base_pct\tover_500_pct\n";

    for( const probe_variant &v : variants ) {
        for( const probe_target &t : targets ) {
            for( int dist = 0; dist <= max_dist; ++dist ) {
                std::vector<int> dealt;
                dealt.reserve( trials );
                for( int i = 0; i < trials; ++i ) {
                    clear_map();
                    clear_avatar();
                    avatar &you = get_avatar();
                    if( !you.has_trait( trait_DEBUG_NODMG ) ) {
                        you.toggle_trait( trait_DEBUG_NODMG );
                    }
                    const tripoint_bub_ms epicentre = you.pos_bub() + tripoint_rel_ms( 25, 0, 0 );
                    monster &m = spawn_test_monster( t.id, epicentre + tripoint_rel_ms( dist, 0, 0 ) );
                    m.set_hp( big_hp );
                    explosion_handler::explosion( &you, epicentre, v.ex );
                    explosion_handler::process_explosions();
                    dealt.push_back( big_hp - m.get_hp() );
                }
                std::sort( dealt.begin(), dealt.end() );
                double sum = 0.0;
                int kills = 0;
                int over_500 = 0;
                for( const int d : dealt ) {
                    sum += d;
                    kills += d >= t.base_hp ? 1 : 0;
                    over_500 += d >= 500 ? 1 : 0;
                }
                out << v.name << '\t' << v.ex.power << '\t' << v.ex.distance_factor << '\t'
                    << v.ex.shrapnel.casing_mass << '\t' << v.ex.shrapnel.fragment_mass << '\t'
                    << t.id << '\t' << dist << '\t' << trials << '\t' << sum / trials << '\t'
                    << dealt[trials / 2] << '\t' << dealt[( trials * 9 ) / 10] << '\t'
                    << dealt.back() << '\t' << 100.0 * kills / trials << '\t'
                    << 100.0 * over_500 / trials << '\n';
                out.flush();
            }
        }
    }
}

// Measurement only (hidden tag): the fragmentation and high explosive coiler slugs as loaded,
// with blast-only versions, and core references.  Writes /tmp/frag_probe.tsv.
TEST_CASE( "frag_coiler_slug_damage_probe", "[.][frag_probe]" )
{
    if( !ammo_effect_AFS_COILER_FRAG.is_valid() ) {
        return;
    }
    const explosion_data frag = ammo_effect_AFS_COILER_FRAG->aoe_explosion_data;
    const explosion_data he = ammo_effect_AFS_COILER_HE->aoe_explosion_data;
    explosion_data frag_blast = frag;
    frag_blast.shrapnel = shrapnel_data();
    explosion_data he_blast = he;
    he_blast.shrapnel = shrapnel_data();
    explosion_data grenade;
    grenade.power = 240.0f;
    grenade.shrapnel = shrapnel_data( 217, 0.02f );
    const std::vector<probe_variant> variants = {
        { "frag", frag }, { "frag_blast_only", frag_blast }, { "he", he },
        { "he_blast_only", he_blast }, { "core_20x66_frag", ammo_effect_FRAG_20x66->aoe_explosion_data },
        { "core_frag_grenade", grenade }
    };
    run_probe( variants, { { "mon_zombie", 80 }, { "mon_zombie_hulk", 480 } }, 4, 100,
    "/tmp/frag_probe.tsv" );
    CHECK( true );
}

// Measurement only (hidden tag): the coiler slugs as loaded and as they were before the
// rebalance (frag power 60; HE power 135 with no shrapnel), across armour from none (zombie)
// to bullet 51 and bash 64 (armoured zombie), plus core references.  Split in three parts so
// they can run in parallel; each writes /tmp/he_probe_<part>.tsv.
static std::vector<probe_variant> he_probe_variants( int part )
{
    const explosion_data frag = ammo_effect_AFS_COILER_FRAG->aoe_explosion_data;
    const explosion_data he = ammo_effect_AFS_COILER_HE->aoe_explosion_data;
    explosion_data frag_before = frag;
    frag_before.power = 60.0f;
    frag_before.shrapnel = shrapnel_data( 30, 0.08f );
    explosion_data he_before = he;
    he_before.power = 135.0f;
    he_before.shrapnel = shrapnel_data();
    explosion_data grenade;
    grenade.power = 240.0f;
    grenade.shrapnel = shrapnel_data( 217, 0.02f );
    switch( part ) {
        case 1:
            return { { "frag", frag }, { "frag_pre_rebalance", frag_before } };
        case 2:
            return { { "he", he }, { "he_pre_rebalance", he_before } };
        default:
            return { { "core_20x66_frag", ammo_effect_FRAG_20x66->aoe_explosion_data },
                { "core_frag_grenade", grenade } };
    }
}

static const std::vector<probe_target> he_probe_targets = {
    { "mon_zombie", 80 }, { "mon_zombie_soldier", 100 }, { "mon_zombie_hulk", 480 },
    { "mon_skeleton_hulk", 480 }, { "mon_zombie_kevlar_2", 300 }, { "mon_zombie_armored", 120 }
};

TEST_CASE( "he_coiler_slug_damage_probe_1", "[.][he_probe]" )
{
    if( ammo_effect_AFS_COILER_HE.is_valid() ) {
        run_probe( he_probe_variants( 1 ), he_probe_targets, 2, 100, "/tmp/he_probe_1.tsv" );
    }
    CHECK( true );
}

TEST_CASE( "he_coiler_slug_damage_probe_2", "[.][he_probe]" )
{
    if( ammo_effect_AFS_COILER_HE.is_valid() ) {
        run_probe( he_probe_variants( 2 ), he_probe_targets, 2, 100, "/tmp/he_probe_2.tsv" );
    }
    CHECK( true );
}

TEST_CASE( "he_coiler_slug_damage_probe_3", "[.][he_probe]" )
{
    if( ammo_effect_AFS_COILER_HE.is_valid() ) {
        run_probe( he_probe_variants( 3 ), he_probe_targets, 2, 100, "/tmp/he_probe_3.tsv" );
    }
    CHECK( true );
}

// Measurement only (hidden tag): core's 20x66mm high explosive and frag rounds beside the
// handmade 20x66mm payloads (built like the coiler slugs).  Writes /tmp/he_probe_20x66.tsv.
TEST_CASE( "he_20x66_damage_probe", "[.][he_probe]" )
{
    const std::vector<probe_variant> variants = {
        { "core_20x66_he", ammo_effect_EXPLOSIVE_20x66->aoe_explosion_data },
        { "core_20x66_frag", ammo_effect_FRAG_20x66->aoe_explosion_data },
        { "handmade_20x66_he", ammo_effect_EXPLOSIVE_20x66_HANDMADE->aoe_explosion_data },
        { "handmade_20x66_frag", ammo_effect_FRAG_20x66_HANDMADE->aoe_explosion_data }
    };
    run_probe( variants, he_probe_targets, 1, 100, "/tmp/he_probe_20x66.tsv" );
    CHECK( true );
}

// Measurement only (hidden tag): candidate shrapnel loads for core's 20x66mm high explosive
// round, which was blast only; power 60 with a 30 g shell was chosen.  Writes
// /tmp/he_probe_20x66_candidates.tsv.
TEST_CASE( "he_20x66_candidate_probe", "[.][he_probe]" )
{
    std::vector<probe_variant> variants;
    for( const std::pair<float, int> &pc : {
             std::make_pair( 60.0f, 30 ), std::make_pair( 60.0f, 24 ), std::make_pair( 80.0f, 30 )
         } ) {
        explosion_data ex;
        ex.power = pc.first;
        ex.shrapnel = shrapnel_data( pc.second, 0.5f );
        variants.push_back( { "he_" + std::to_string( static_cast<int>( pc.first ) ) + "_" +
                              std::to_string( pc.second ), ex } );
    }
    run_probe( variants, he_probe_targets, 1, 100, "/tmp/he_probe_20x66_candidates.tsv" );
    CHECK( true );
}

// Measurement only (hidden tag): fragment sizes for the handmade 20x66mm frag payload, whose
// hand-scored shell breaks less cleanly than a factory one, beside Rivtech's frag round.
// Writes /tmp/frag_probe_20x66_candidates.tsv.
TEST_CASE( "frag_20x66_candidate_probe", "[.][frag_probe]" )
{
    std::vector<probe_variant> variants = {
        { "core_20x66_frag", ammo_effect_FRAG_20x66->aoe_explosion_data },
        { "handmade_0.08", ammo_effect_FRAG_20x66_HANDMADE->aoe_explosion_data }
    };
    for( const float fragment : {
             0.12f, 0.15f, 0.2f
         } ) {
        explosion_data ex = ammo_effect_FRAG_20x66_HANDMADE->aoe_explosion_data;
        ex.shrapnel = shrapnel_data( ex.shrapnel.casing_mass, fragment );
        char name[32];
        std::snprintf( name, sizeof( name ), "handmade_%.2f", fragment );
        variants.push_back( { name, ex } );
    }
    run_probe( variants, he_probe_targets, 1, 100, "/tmp/frag_probe_20x66_candidates.tsv" );
    CHECK( true );
}
