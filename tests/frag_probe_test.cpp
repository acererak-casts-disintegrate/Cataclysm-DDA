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

// Measurement only (hidden tag): damage a lone target takes from one explosion at a given
// distance from the epicentre, over many trials, for the fragmentation coiler slug as it
// stands, the proposed rebalance, and core references.  Writes /tmp/frag_probe.tsv.
TEST_CASE( "frag_coiler_slug_damage_probe", "[.][frag_probe]" )
{
    if( !ammo_effect_AFS_COILER_FRAG.is_valid() ) {
        return;
    }
    constexpr int trials = 100;
    constexpr int big_hp = 1000000;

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

    const std::vector<probe_target> targets = {
        { "mon_zombie", 80 }, { "mon_zombie_hulk", 480 }
    };

    std::ofstream out( "/tmp/frag_probe.tsv" );
    out << "variant\tpower\tdistance_factor\tcasing_g\tfragment_g\ttarget\tdistance\ttrials"
        "\tmean\tmedian\tp90\tmax\tkill_base_pct\tover_500_pct\n";

    for( const probe_variant &v : variants ) {
        for( const probe_target &t : targets ) {
            for( int dist = 0; dist <= 4; ++dist ) {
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
                const double mean = sum / trials;
                const int median = dealt[trials / 2];
                const int p90 = dealt[( trials * 9 ) / 10];
                const int max = dealt.back();
                out << v.name << '\t' << v.ex.power << '\t' << v.ex.distance_factor << '\t'
                    << v.ex.shrapnel.casing_mass << '\t' << v.ex.shrapnel.fragment_mass << '\t'
                    << t.id << '\t' << dist << '\t' << trials << '\t' << mean << '\t' << median
                    << '\t' << p90 << '\t' << max << '\t' << 100.0 * kills / trials << '\t'
                    << 100.0 * over_500 / trials << '\n';
                out.flush();
            }
        }
    }
    CHECK( true );
}
