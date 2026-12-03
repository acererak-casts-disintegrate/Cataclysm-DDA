#pragma once
#ifndef CATA_SRC_AI_MODEL_H
#define CATA_SRC_AI_MODEL_H

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "type_id.h"

class Character;
class JsonObject;
class inventory;
class item;
class recipe;

/** A range of recipes an AI model knows about or refuses to help with. Empty fields match anything. */
struct ai_model_scope {
    crafting_category_id category;
    std::string subcategory;
    /** A recipe flag, such as RESTRICTED_KNOWLEDGE */
    std::string flag;
    /** Only used when listing what a model knows */
    int max_difficulty = 10;

    bool matches( const recipe &rec ) const;
    void deserialize( const JsonObject &jo );
};

/** The "ai_model" block of an AI model file's item type. */
struct islot_ai_model {
    /** How many levels below a recipe's difficulty the model can coach you through it */
    int coaching = 0;
    /** How many times faster it makes the computer-work share of an "ai_assist" recipe */
    float assist = 1.0f;
    std::vector<ai_model_scope> knows;
    std::vector<ai_model_scope> refuses;
    /** Highest theoretical knowledge level it can tutor each skill to */
    std::map<skill_id, int> tutors;
    /** Percent chance each judgement it makes in a consultation is right */
    int accuracy = 50;
    /** Whether it reads images as well as text */
    bool vision = false;
    /** Skill levels it adds to offensive hacking */
    int hacking = 0;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

namespace ai_models
{

enum class run_speed : int {
    unavailable,
    /** Only fits by overflowing into a machine's slow memory */
    slow,
    fast
};

/** Speed multiplier for AI work when a model overflows into slow memory */
constexpr float slow_memory_speed = 0.2f;

/** Fast and fast-plus-overflow memory, in GB, of the best powered machines in an inventory. */
struct machine_memory {
    int fast = 0;
    int total = 0;
};
machine_memory best_machine_memory( const inventory &inv, const Character *who );

/** Whether @p machine has the power to run models: no power need, or enough charge. */
bool machine_powered( const item &machine, const Character *who );

/** Whether @p machine, if powered, can run @p model at @p speed or better. */
bool can_host( const item &machine, const item &model, run_speed speed );

/** Memory a model needs to run, in GB: the size of its file. */
double memory_needed( const item &model );

run_speed speed_on( const item &model, const machine_memory &memory );

/** Whether the files on @p device can be used: those on a locked device can't. */
bool files_readable( const item &device );

/** AI model files on powered devices in @p inv that some machine there can run. */
std::vector<std::pair<const item *, run_speed>> runnable_models( const inventory &inv,
        const Character &who );

/** Whether @p model refuses to help with @p rec. */
bool refuses( const item &model, const recipe &rec );
/** Whether @p model knows @p rec well enough to act as a reference for it, ignoring the crafter's skill. */
bool knows( const item &model, const recipe &rec );

/** Recipes the models runnable in @p inv can guide @p who through, with the skill each needs. */
std::vector<std::pair<const recipe *, int>> referenced_recipes( const inventory &inv,
        const Character &who );

/** Crafting speed multiplier for a recipe with an "ai_assist" share. */
float assist_multiplier( const recipe &rec, const inventory &inv, const Character &who );

/** Best knowledge level the models runnable in @p inv can tutor @p skill to, and how fast. */
std::pair<int, run_speed> best_tutor( const skill_id &skill, const inventory &inv,
                                      const Character &who );

/** The model runnable in @p inv that best tutors @p skill (highest limit, then fastest), or null. */
std::pair<const item *, run_speed> best_tutor_model( const skill_id &skill, const inventory &inv,
        const Character &who );

/** The model doing a recipe's computer work, and the share of the crafting time it works. */
struct ai_job {
    const item *model = nullptr;
    run_speed speed = run_speed::unavailable;
    float duty = 0.0f;
};
/** The AI work @p rec puts a model in @p inv to: tutoring, a consultation or an "ai_assist" share. */
ai_job current_job( const recipe &rec, const inventory &inv, const Character &who );

/**
 * Highest theoretical knowledge an "AI_TUTORING" practice recipe can take @p who to: its skill
 * limit, or the tutoring limit of the best model runnable in @p inv if that is lower.
 */
int tutoring_cap( const recipe &rec, const inventory &inv, const Character &who );

/**
 * The model in @p inv that an "AI_CONSULT" recipe consults: of the runnable models its tools
 * list that don't refuse it, the most accurate, then the fastest. Null if there is none.
 */
std::pair<const item *, run_speed> best_consultant( const recipe &rec, const inventory &inv,
        const Character &who );

/**
 * Skill levels added to offensive hacking: the best runnable model's "hacking", halved if it
 * overflows into slow memory, plus one for hacking software within reach.
 */
float hacking_bonus( const inventory &inv, const Character &who );

} // namespace ai_models

#endif // CATA_SRC_AI_MODEL_H
