#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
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
static const ammo_effect_str_id ammo_effect_FRAG_20x66( "FRAG_20x66" );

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

// Measurement only (hidden tag): the fragmentation coiler slug as it stands, the proposed
// rebalance (power 60 -> 16, same casing), and core references.  Writes /tmp/frag_probe.tsv.
TEST_CASE( "frag_coiler_slug_damage_probe", "[.][frag_probe]" )
{
    if( !ammo_effect_AFS_COILER_FRAG.is_valid() ) {
        return;
    }
    std::vector<probe_variant> variants;
    const explosion_data frag_now = ammo_effect_AFS_COILER_FRAG->aoe_explosion_data;
    variants.push_back( { "frag_current", frag_now } );
    explosion_data frag_new = frag_now;
    frag_new.power = 16.0f;
    variants.push_back( { "frag_proposed", frag_new } );
    explosion_data blast_now = frag_now;
    blast_now.shrapnel = shrapnel_data();
    variants.push_back( { "frag_current_blast_only", blast_now } );
    explosion_data blast_new = frag_new;
    blast_new.shrapnel = shrapnel_data();
    variants.push_back( { "frag_proposed_blast_only", blast_new } );
    variants.push_back( { "core_20x66_frag", ammo_effect_FRAG_20x66->aoe_explosion_data } );
    variants.push_back( { "he_coiler_current", ammo_effect_AFS_COILER_HE->aoe_explosion_data } );
    explosion_data grenade;
    grenade.power = 240.0f;
    grenade.shrapnel = shrapnel_data( 217, 0.02f );
    variants.push_back( { "core_frag_grenade", grenade } );

    run_probe( variants, { { "mon_zombie", 80 }, { "mon_zombie_hulk", 480 } }, 4, 100,
    "/tmp/frag_probe.tsv" );
    CHECK( true );
}

// Measurement only (hidden tag): high explosive against fragmentation coiler slugs across
// armour, from none (zombie) to bullet 51 and bash 64 (armoured zombie).  Split in three parts
// so they can run in parallel; each writes /tmp/he_probe_<part>.tsv.  The natural-fragmentation
// HE variants are exploratory: the shell's 29 g of steel breaking into 0.5 g fragments, the
// size core uses for improvised casings.
static std::vector<probe_variant> he_probe_variants( int part )
{
    const explosion_data frag_now = ammo_effect_AFS_COILER_FRAG->aoe_explosion_data;
    explosion_data frag_new = frag_now;
    frag_new.power = 16.0f;
    const explosion_data he_now = ammo_effect_AFS_COILER_HE->aoe_explosion_data;
    explosion_data he_scaled = he_now;
    he_scaled.power = 51.0f;
    explosion_data he_now_nat = he_now;
    he_now_nat.shrapnel = shrapnel_data( 29, 0.5f );
    explosion_data he_scaled_nat = he_scaled;
    he_scaled_nat.shrapnel = shrapnel_data( 29, 0.5f );
    switch( part ) {
        case 1:
            return { { "frag_current", frag_now }, { "frag_proposed", frag_new } };
        case 2:
            return { { "he_current", he_now }, { "he_payload_scaled", he_scaled } };
        default:
            return { { "he_current_natural_frag", he_now_nat },
                { "he_scaled_natural_frag", he_scaled_nat } };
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
