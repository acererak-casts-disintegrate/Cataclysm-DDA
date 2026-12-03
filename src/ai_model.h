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
    /**
     * GB read for each token: for a model made of many experts, only those working on each
     * token. 0 means the whole file.
     */
    double active_memory = 0.0;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

namespace ai_models
{

/** Share of the memory-bandwidth limit on token generation that real systems reach. */
constexpr double bandwidth_efficiency = 0.7;
/**
 * Tokens per second at which a model keeps up with whoever is working with it, counting the
 * reasoning it does before answering; more brings nothing.
 */
constexpr double full_pace_tokens_per_second = 50.0;

/** Memory a model needs to run, in GB: the size of its file. */
double memory_needed( const item &model );
/** Memory a model reads for each token it generates, in GB: all of it, or for a model made of
 * many experts, only those that work on each token. */
double memory_read_per_token( const item &model );

/** Whether @p machine has the power to run models: no power need, or enough charge. */
bool machine_powered( const item &machine, const Character *who );

/**
 * Tokens per second @p machine generates running @p model, or 0 if it can't hold it: its memory
 * bandwidth over the memory read per token, reading the share that overflows into its slower
 * memory at that memory's bandwidth.
 */
double tokens_per_second( const item &machine, const item &model );

/** Share of full working speed at @p tokens_per_second: 1 at full_pace_tokens_per_second or more. */
float pace( double tokens_per_second );

/** Pace of @p model on the fastest powered machine in @p inv, or 0 if none of them can run it. */
float best_pace( const item &model, const inventory &inv, const Character *who );

/** Whether the files on @p device can be used: those on a locked device can't. */
bool files_readable( const item &device );

/** AI model files on powered devices in @p inv that some machine there can run, and their pace. */
std::vector<std::pair<const item *, float>> runnable_models( const inventory &inv,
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

/** Best knowledge level the models runnable in @p inv can tutor @p skill to, and at what pace. */
std::pair<int, float> best_tutor( const skill_id &skill, const inventory &inv,
                                  const Character &who );

/** The model runnable in @p inv that best tutors @p skill (highest limit, then fastest), or null. */
std::pair<const item *, float> best_tutor_model( const skill_id &skill, const inventory &inv,
        const Character &who );

/** The model doing a recipe's computer work, its pace, and the share of the crafting time it works. */
struct ai_job {
    const item *model = nullptr;
    float pace = 0.0f;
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
std::pair<const item *, float> best_consultant( const recipe &rec, const inventory &inv,
        const Character &who );

/**
 * Skill levels added to offensive hacking: the best runnable model's "hacking" at its pace, plus
 * one for hacking software within reach.
 */
float hacking_bonus( const inventory &inv, const Character &who );

} // namespace ai_models

#endif // CATA_SRC_AI_MODEL_H
