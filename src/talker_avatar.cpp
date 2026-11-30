#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "debug.h"
#include "enums.h"
#include "game.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "npctrade.h"
#include "output.h"
#include "talker.h"
#include "talker_avatar.h"
#include "translation.h"
#include "translations.h"

static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_pet( "pet" );

static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );

static const trait_id trait_PROF_FOODP( "PROF_FOODP" );

std::vector<std::string> talker_avatar_const::get_topics( bool ) const
{
    std::vector<std::string> add_topics;
    if( has_trait( trait_PROF_FOODP ) &&
        !( is_wearing( itype_foodperson_mask ) ||
           is_wearing( itype_foodperson_mask_on ) ) ) {
        add_topics.emplace_back( "TALK_NOFACE" );
    }
    return add_topics;
}

int talker_avatar_const::parse_mod( const std::string &attribute, const int factor ) const
{
    int modifier = 0;
    if( attribute == "U_INTIMIDATE" ) {
        modifier = me_chr->intimidation();
    }
    modifier *= factor;
    return modifier;
}

int talker_avatar_const::trial_chance_mod( const std::string &trial_type ) const
{
    int chance = 0;
    const social_modifiers &me_mods = me_chr->get_mutation_bionic_social_mods();
    if( trial_type == "lie" ) {
        chance += me_chr->lie_skill() + me_mods.lie;
    } else if( trial_type == "persuade" ) {
        chance += me_chr->persuade_skill() + me_mods.persuade;
    } else if( trial_type == "intimidate" ) {
        chance += me_chr->intimidation() + me_mods.intimidate;
    }
    return chance;
}

int talker_avatar_const::get_daily_calories( int day, std::string const &type ) const
{
    return me_chr->get_daily_calories( day, type );
}

bool talker_avatar::buy_monster( talker &seller, const mtype_id &mtype, int cost,
                                 int count, bool pacified, const translation &name )
{
    npc *seller_guy = seller.get_npc();
    if( !seller_guy ) {
        popup( _( "%s can't sell you any %s" ), seller.disp_name(), mtype.obj().nname( 2 ) );
        return false;
    }

    // Credit-only purchases are charged after a successful placement so a
    // failed spawn never takes the money.  If the player must open the trade
    // UI, charge first and refund the price as credit if placement fails.
    const bool pay_first = cost > 0 && seller_guy->op_of_u.owed < cost;
    if( pay_first && !npc_trading::pay_npc( *seller_guy, cost ) ) {
        popup( _( "You can't afford it!" ) );
        return false;
    }

    std::vector<monster *> placed;
    if( count > 0 ) {
        placed.reserve( count );
    }
    for( int i = 0; i < count; i++ ) {
        monster *const mon_ptr = g->place_critter_around( mtype, me_chr->pos_bub(), 3 );
        if( !mon_ptr ) {
            break;
        }
        mon_ptr->friendly = -1;
        mon_ptr->add_effect( effect_pet, 1_turns, true );
        if( pacified ) {
            mon_ptr->add_effect( effect_pacified, 1_turns, true );
        }
        if( !name.empty() ) {
            mon_ptr->unique_name = name.translated();
        }
        placed.push_back( mon_ptr );
    }

    if( static_cast<int>( placed.size() ) != count ) {
        for( monster *const mon : placed ) {
            g->remove_zombie( *mon );
        }
        if( pay_first ) {
            // Trade may have taken items rather than credit; restore the
            // purchase price as credit so the player is not out of pocket.
            seller_guy->op_of_u.owed += cost;
        }
        add_msg_debug( debugmode::DF_TALKER,
                       "Cannot place u_buy_monster, no valid placement locations." );
        //~ %1$s is the NPC name, %2$s is a monster name (already pluralized)
        popup( _( "%1$s says there isn't enough room here for the %2$s." ),
               seller_guy->get_name(), mtype.obj().nname( count ) );
        return false;
    }

    if( cost > 0 && !pay_first && !npc_trading::pay_npc( *seller_guy, cost ) ) {
        // Should be unreachable: we already know credit covers the cost.
        for( monster *const mon : placed ) {
            g->remove_zombie( *mon );
        }
        popup( _( "You can't afford it!" ) );
        return false;
    }

    if( name.empty() ) {
        popup( _( "%1$s gives you %2$d %3$s." ), seller_guy->get_name(),
               count, mtype.obj().nname( count ) );
    } else {
        popup( _( "%1$s gives you %2$s." ), seller_guy->get_name(), name );
    }
    return true;
}
