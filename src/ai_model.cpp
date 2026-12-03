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

static const quality_id qual_MODEL_BANDWIDTH( "MODEL_BANDWIDTH" );
static const quality_id qual_MODEL_BANDWIDTH_SPILL( "MODEL_BANDWIDTH_SPILL" );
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
    optional( jo, was_loaded, "active_memory", active_memory, 0.0 );
}

namespace ai_models
{

// A machine only offers its memory while it has power
bool machine_powered( const item &machine, const Character *who )
{
    return machine.ammo_required() == 0 || machine.ammo_sufficient( who );
}

double memory_needed( const item &model )
{
    // 1 GB is 1000 * 1000 KB
    return static_cast<double>( model.ememory_size().value() ) / 1000000.0;
}

double memory_read_per_token( const item &model )
{
    const double active = model.type->ai_model ? model.type->ai_model->active_memory : 0.0;
    return active > 0.0 ? active : memory_needed( model );
}

double tokens_per_second( const item &machine, const item &model )
{
    const int fast = machine.get_quality_nonrecursive( qual_MODEL_MEMORY, false );
    if( fast <= 0 || machine.is_broken() ) {
        return 0.0;
    }
    const int spill = std::max( 0, machine.get_quality_nonrecursive( qual_MODEL_MEMORY_SPILL, false ) );
    const double needed = memory_needed( model );
    if( needed > fast + spill ) {
        return 0.0;
    }
    const double fast_bandwidth = std::max( 1, machine.get_quality_nonrecursive( qual_MODEL_BANDWIDTH,
                                            false ) );
    const double spill_bandwidth = std::max( 1,
                                   machine.get_quality_nonrecursive( qual_MODEL_BANDWIDTH_SPILL,
                                           false ) );
    // Each token reads its share of the model from fast memory and the rest from slow memory
    const double spilled = needed > fast ? ( needed - fast ) / needed : 0.0;
    const double seconds_per_token = memory_read_per_token( model ) *
                                     ( ( 1.0 - spilled ) / fast_bandwidth + spilled / spill_bandwidth );
    return bandwidth_efficiency / seconds_per_token;
}

float pace( double tokens_per_second )
{
    return static_cast<float>( std::clamp( tokens_per_second / full_pace_tokens_per_second, 0.0,
                                           1.0 ) );
}

float best_pace( const item &model, const inventory &inv, const Character *who )
{
    float best = 0.0f;
    for( const std::list<item> *stack : inv.const_slice() ) {
        const item &machine = stack->front();
        if( machine.get_quality_nonrecursive( qual_MODEL_MEMORY, false ) <= 0 ||
            !machine_powered( machine, who ) ) {
            continue;
        }
        best = std::max( best, pace( tokens_per_second( machine, model ) ) );
    }
    return best;
}

bool files_readable( const item &device )
{
    return device.get_contents().get_pockets( []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::E_FILE_STORAGE ) && pocket.is_forbidden();
    } ).empty();
}

std::vector<std::pair<const item *, float>> runnable_models( const inventory &inv,
        const Character &who )
{
    std::vector<std::pair<const item *, float>> models;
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
            const float model_pace = best_pace( *file, inv, &who );
            if( model_pace > 0.0f ) {
                models.emplace_back( file, model_pace );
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
    const std::vector<std::pair<const item *, float>> models = runnable_models( inv, who );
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
        for( const std::pair<const item *, float> &model : models ) {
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
static std::pair<std::pair<const item *, float>, float> best_assistant( const recipe &rec,
        const inventory &inv, const Character &who )
{
    std::pair<std::pair<const item *, float>, float> best( { nullptr, 0.0f }, 1.0f );
    if( rec.ai_assist <= 0.0f ) {
        return best;
    }
    for( const std::pair<const item *, float> &model : runnable_models( inv, who ) ) {
        if( refuses( *model.first, rec ) ) {
            continue;
        }
        // A model too slow to keep up gives only part of its help
        const float assist = 1.0f + ( model.first->type->ai_model->assist - 1.0f ) * model.second;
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

std::pair<const item *, float> best_tutor_model( const skill_id &skill, const inventory &inv,
        const Character &who )
{
    std::pair<const item *, float> best( nullptr, 0.0f );
    int best_cap = 0;
    for( const std::pair<const item *, float> &model : runnable_models( inv, who ) ) {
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

std::pair<int, float> best_tutor( const skill_id &skill, const inventory &inv,
                                  const Character &who )
{
    const std::pair<const item *, float> model = best_tutor_model( skill, inv, who );
    if( model.first == nullptr ) {
        return { 0, 0.0f };
    }
    return { model.first->type->ai_model->tutors.at( skill ), model.second };
}

ai_job current_job( const recipe &rec, const inventory &inv, const Character &who )
{
    ai_job job;
    if( rec.has_flag( "AI_TUTORING" ) ) {
        std::tie( job.model, job.pace ) = best_tutor_model( rec.skill_used, inv, who );
        job.duty = 1.0f;
    } else if( rec.has_flag( "AI_CONSULT" ) ) {
        std::tie( job.model, job.pace ) = best_consultant( rec, inv, who );
        job.duty = 1.0f;
    } else if( rec.ai_assist > 0.0f ) {
        const std::pair<std::pair<const item *, float>, float> best = best_assistant( rec, inv, who );
        if( best.second > 1.0f ) {
            std::tie( job.model, job.pace ) = best.first;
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

std::pair<const item *, float> best_consultant( const recipe &rec, const inventory &inv,
        const Character &who )
{
    std::set<itype_id> listed;
    for( const std::vector<tool_comp> &alternatives : rec.simple_requirements().get_tools() ) {
        for( const tool_comp &tool : alternatives ) {
            listed.insert( tool.type );
        }
    }
    std::pair<const item *, float> best( nullptr, 0.0f );
    for( const std::pair<const item *, float> &model : runnable_models( inv, who ) ) {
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
    for( const std::pair<const item *, float> &model : runnable_models( inv, who ) ) {
        // A model too slow to keep up gives only part of its help
        best = std::max( best, model.first->type->ai_model->hacking * model.second );
    }
    if( inv.has_tools( itype_software_hacking, 1 ) ) {
        best += 1.0f;
    }
    return best;
}

} // namespace ai_models
