#include "ai_model.h"

#include <algorithm>
#include <climits>
#include <list>
#include <set>
#include <tuple>
#include <utility>

#include "character.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "itype.h"
#include "pocket_type.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "skill.h"
#include "units.h"

static const itype_id itype_software_hacking( "software_hacking" );

static const quality_id qual_MODEL_MEMORY( "MODEL_MEMORY" );
static const quality_id qual_MODEL_MEMORY_SPILL( "MODEL_MEMORY_SPILL" );

bool ai_model_scope::matches( const recipe &rec ) const
{
    if( !category.is_empty() && rec.category != category ) {
        return false;
    }
    if( !subcategory.empty() && rec.subcategory != subcategory ) {
        return false;
    }
    if( !flag.empty() && !rec.has_flag( flag ) ) {
        return false;
    }
    return true;
}

void ai_model_scope::deserialize( const JsonObject &jo )
{
    optional( jo, false, "category", category );
    optional( jo, false, "subcategory", subcategory );
    optional( jo, false, "flag", flag );
    optional( jo, false, "max_difficulty", max_difficulty, 10 );
}

void islot_ai_model::deserialize( const JsonObject &item_jo )
{
    if( !item_jo.has_object( "ai_model" ) ) {
        return;
    }
    const JsonObject jo = item_jo.get_object( "ai_model" );
    optional( jo, was_loaded, "coaching", coaching, 0 );
    optional( jo, was_loaded, "assist", assist, 1.0f );
    optional( jo, was_loaded, "knows", knows );
    optional( jo, was_loaded, "refuses", refuses );
    optional( jo, was_loaded, "tutors", tutors );
    optional( jo, was_loaded, "accuracy", accuracy, 50 );
    optional( jo, was_loaded, "vision", vision, false );
    optional( jo, was_loaded, "hacking", hacking, 0 );
}

namespace ai_models
{

// A machine only offers its memory while it has power
bool machine_powered( const item &machine, const Character *who )
{
    return machine.ammo_required() == 0 || machine.ammo_sufficient( who );
}

bool can_host( const item &machine, const item &model, run_speed speed )
{
    const int fast = machine.get_quality( qual_MODEL_MEMORY, false );
    if( fast <= 0 || machine.is_broken() || speed == run_speed::unavailable ) {
        return false;
    }
    const int spill = std::max( 0, machine.get_quality( qual_MODEL_MEMORY_SPILL, false ) );
    return speed_on( model, machine_memory{ fast, fast + spill } ) >= speed;
}

machine_memory best_machine_memory( const inventory &inv, const Character *who )
{
    machine_memory best;
    for( const std::list<item> *stack : inv.const_slice() ) {
        const item &machine = stack->front();
        const int fast = machine.get_quality( qual_MODEL_MEMORY, false );
        if( fast <= 0 || machine.is_broken() || !machine_powered( machine, who ) ) {
            continue;
        }
        const int spill = std::max( 0, machine.get_quality( qual_MODEL_MEMORY_SPILL, false ) );
        best.fast = std::max( best.fast, fast );
        best.total = std::max( best.total, fast + spill );
    }
    return best;
}

double memory_needed( const item &model )
{
    // 1 GB is 1000 * 1000 KB
    return static_cast<double>( model.ememory_size().value() ) / 1000000.0;
}

run_speed speed_on( const item &model, const machine_memory &memory )
{
    const double needed = memory_needed( model );
    if( needed <= memory.fast ) {
        return run_speed::fast;
    }
    if( needed <= memory.total ) {
        return run_speed::slow;
    }
    return run_speed::unavailable;
}

bool files_readable( const item &device )
{
    return device.get_contents().get_pockets( []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::E_FILE_STORAGE ) && pocket.is_forbidden();
    } ).empty();
}

std::vector<std::pair<const item *, run_speed>> runnable_models( const inventory &inv,
        const Character &who )
{
    std::vector<std::pair<const item *, run_speed>> models;
    const machine_memory memory = best_machine_memory( inv, &who );
    if( memory.total <= 0 ) {
        return models;
    }
    for( const std::list<item> *stack : inv.const_slice() ) {
        const item &device = stack->front();
        if( !device.is_estorage() || device.is_broken_on_active() || !device.ammo_sufficient( &who ) ||
            !files_readable( device ) ) {
            continue;
        }
        for( const item *file : device.efiles() ) {
            if( !file->type->ai_model ) {
                continue;
            }
            const run_speed speed = speed_on( *file, memory );
            if( speed != run_speed::unavailable ) {
                models.emplace_back( file, speed );
            }
        }
    }
    return models;
}

bool refuses( const item &model, const recipe &rec )
{
    const std::vector<ai_model_scope> &refused = model.type->ai_model->refuses;
    return std::any_of( refused.begin(), refused.end(), [&rec]( const ai_model_scope & scope ) {
        return scope.matches( rec );
    } );
}

bool knows( const item &model, const recipe &rec )
{
    if( refuses( model, rec ) ) {
        return false;
    }
    const std::vector<ai_model_scope> &known = model.type->ai_model->knows;
    return std::any_of( known.begin(), known.end(), [&rec]( const ai_model_scope & scope ) {
        return scope.matches( rec ) && rec.difficulty <= scope.max_difficulty;
    } );
}

std::vector<std::pair<const recipe *, int>> referenced_recipes( const inventory &inv,
        const Character &who )
{
    std::vector<std::pair<const recipe *, int>> result;
    const std::vector<std::pair<const item *, run_speed>> models = runnable_models( inv, who );
    if( models.empty() ) {
        return result;
    }
    for( const auto &entry : recipe_dict ) {
        const recipe &rec = entry.second;
        if( rec.obsolete || rec.never_learn || rec.is_practice() || rec.is_nested() ||
            rec.is_blueprint() || rec.has_flag( "SECRET" ) ) {
            continue;
        }
        // The lowest skill any of the models can coach the crafter through it at
        int needed = INT_MAX;
        for( const std::pair<const item *, run_speed> &model : models ) {
            if( knows( *model.first, rec ) ) {
                needed = std::min( needed, std::max( 0, rec.difficulty - model.first->type->ai_model->coaching ) );
            }
        }
        if( needed != INT_MAX && who.get_knowledge_level( rec.skill_used ) >= needed ) {
            result.emplace_back( &rec, needed );
        }
    }
    return result;
}

// The model that speeds up @p rec's computer-work share most, and by how much
static std::pair<std::pair<const item *, run_speed>, float> best_assistant( const recipe &rec,
        const inventory &inv, const Character &who )
{
    std::pair<std::pair<const item *, run_speed>, float> best( { nullptr, run_speed::unavailable },
            1.0f );
    if( rec.ai_assist <= 0.0f ) {
        return best;
    }
    for( const std::pair<const item *, run_speed> &model : runnable_models( inv, who ) ) {
        if( refuses( *model.first, rec ) ) {
            continue;
        }
        float assist = model.first->type->ai_model->assist;
        if( model.second == run_speed::slow ) {
            assist = 1.0f + ( assist - 1.0f ) * slow_memory_speed;
        }
        if( assist > best.second ) {
            best = { model, assist };
        }
    }
    return best;
}

float assist_multiplier( const recipe &rec, const inventory &inv, const Character &who )
{
    const float best = best_assistant( rec, inv, who ).second;
    if( best <= 1.0f ) {
        return 1.0f;
    }
    // Only the computer-work share of the task speeds up
    const float share = std::min( rec.ai_assist, 1.0f );
    return 1.0f / ( ( 1.0f - share ) + share / best );
}

std::pair<const item *, run_speed> best_tutor_model( const skill_id &skill, const inventory &inv,
        const Character &who )
{
    std::pair<const item *, run_speed> best( nullptr, run_speed::unavailable );
    int best_cap = 0;
    for( const std::pair<const item *, run_speed> &model : runnable_models( inv, who ) ) {
        const std::map<skill_id, int> &tutors = model.first->type->ai_model->tutors;
        const auto iter = tutors.find( skill );
        if( iter == tutors.end() ) {
            continue;
        }
        // Prefer the higher cap, then the faster model
        if( iter->second > best_cap || ( iter->second == best_cap && model.second > best.second ) ) {
            best = model;
            best_cap = iter->second;
        }
    }
    return best;
}

std::pair<int, run_speed> best_tutor( const skill_id &skill, const inventory &inv,
                                      const Character &who )
{
    const std::pair<const item *, run_speed> model = best_tutor_model( skill, inv, who );
    if( model.first == nullptr ) {
        return { 0, run_speed::unavailable };
    }
    return { model.first->type->ai_model->tutors.at( skill ), model.second };
}

ai_job current_job( const recipe &rec, const inventory &inv, const Character &who )
{
    ai_job job;
    if( rec.has_flag( "AI_TUTORING" ) ) {
        std::tie( job.model, job.speed ) = best_tutor_model( rec.skill_used, inv, who );
        job.duty = 1.0f;
    } else if( rec.has_flag( "AI_CONSULT" ) ) {
        std::tie( job.model, job.speed ) = best_consultant( rec, inv, who );
        job.duty = 1.0f;
    } else if( rec.ai_assist > 0.0f ) {
        const std::pair<std::pair<const item *, run_speed>, float> best = best_assistant( rec, inv, who );
        if( best.second > 1.0f ) {
            std::tie( job.model, job.speed ) = best.first;
            // The model works only through the computer-work share, which it has sped up
            const float share = std::min( rec.ai_assist, 1.0f );
            job.duty = ( share / best.second ) / ( ( 1.0f - share ) + share / best.second );
        }
    }
    if( job.model == nullptr ) {
        job = ai_job();
    }
    return job;
}

int tutoring_cap( const recipe &rec, const inventory &inv, const Character &who )
{
    // A practice recipe's skill limit is the highest level it can reach, as for practical skill
    const int limit = rec.is_practice() ? rec.practice_data->skill_limit : MAX_SKILL;
    return std::min( limit, best_tutor( rec.skill_used, inv, who ).first );
}

std::pair<const item *, run_speed> best_consultant( const recipe &rec, const inventory &inv,
        const Character &who )
{
    std::set<itype_id> listed;
    for( const std::vector<tool_comp> &alternatives : rec.simple_requirements().get_tools() ) {
        for( const tool_comp &tool : alternatives ) {
            listed.insert( tool.type );
        }
    }
    std::pair<const item *, run_speed> best( nullptr, run_speed::unavailable );
    for( const std::pair<const item *, run_speed> &model : runnable_models( inv, who ) ) {
        if( listed.count( model.first->typeId() ) == 0 || refuses( *model.first, rec ) ) {
            continue;
        }
        if( best.first == nullptr ) {
            best = model;
            continue;
        }
        const int accuracy = model.first->type->ai_model->accuracy;
        const int best_accuracy = best.first->type->ai_model->accuracy;
        if( accuracy > best_accuracy || ( accuracy == best_accuracy && model.second > best.second ) ) {
            best = model;
        }
    }
    return best;
}

float hacking_bonus( const inventory &inv, const Character &who )
{
    float best = 0.0f;
    for( const std::pair<const item *, run_speed> &model : runnable_models( inv, who ) ) {
        float bonus = model.first->type->ai_model->hacking;
        if( model.second == run_speed::slow ) {
            bonus /= 2.0f;
        }
        best = std::max( best, bonus );
    }
    if( inv.has_tools( itype_software_hacking, 1 ) ) {
        best += 1.0f;
    }
    return best;
}

} // namespace ai_models
