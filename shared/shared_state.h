#pragma once

// shared include file
#include <semaphore.h>
#include <sys/types.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>

#define SHM_NAME        "/chrono_rift_state"
#define MAX_PLAYERS     4
#define MAX_ENEMIES     9
#define MAX_ENTITIES    (MAX_PLAYERS + MAX_ENEMIES)
#define INVENTORY_SIZE  20
#define MAX_LONG_STORAGE 32
#define MAX_STAMINA_PLAYER 100
#define MAX_STAMINA_ENEMY  150
#define TOTAL_KILLS_TO_WIN 10
#define STUN_DURATION      3
#define ULTIMATE_PAUSE    10
#define NPC_TURN_TIMEOUT   3

#define SOLAR_CORE_SLOT 10
#define LUNAR_BLADE_SLOT 10
#define IRON_HALBERD_SLOT 7
#define VENOM_DAGGER_SLOT 4
#define THUNDERSTAFF_SLOT 6
#define OBSIDIAN_AXE_SLOT 5
#define FROSTBOW_SLOT 6
#define SPLINTER_STICK 2

typedef enum {
    WPN_NONE = 0,
    WPN_SOLAR_CORE,
    WPN_LUNAR_BLADE,
    WPN_IRON_HALBERD,
    WPN_VENOM_DAGGER,
    WPN_THUNDERSTAFF,
    WPN_OBSIDIAN_AXE,
    WPN_FROSTBOW,
    WPN_SPLINTER_STICK,
    WPN_ECLIPSE_RELIC,
} WeaponID;

typedef struct {
    WeaponID id;
    int slot_size;
    int damage;
    char name[32];
} WeaponInfo;

static const WeaponInfo WEAPON_TABLE[] = {
    {WPN_NONE,         0,  0,  "None"},
    {WPN_SOLAR_CORE,   10, 95, "Solar Core"},
    {WPN_LUNAR_BLADE,  10, 90, "Lunar Blade"},
    {WPN_IRON_HALBERD, 7,  55, "Iron Halberd"},
    {WPN_VENOM_DAGGER, 4,  30, "Venom Dagger"},
    {WPN_THUNDERSTAFF, 6,  50, "Thunderstaff"},
    {WPN_OBSIDIAN_AXE, 5,  45, "Obsidian Axe"},
    {WPN_FROSTBOW,     6,  48, "Frostbow"},
    {WPN_SPLINTER_STICK,2, 12, "Splinter Stick"},
    {WPN_ECLIPSE_RELIC, 5, 60, "Eclipse Relic"},
};

typedef enum {
    ACTION_NONE = 0,
    ACTION_ATTACK_STRIKE,
    ACTION_ATTACK_STUN,
    ACTION_ATTACK_EXHAUST,
    ACTION_USE_WEAPON,
    ACTION_SWAP_IN,
    ACTION_HEAL,
    ACTION_SKIP,
    ACTION_ULTIMATE,
    ACTION_PICKUP_ECLIPSE,
} ActionType;

typedef struct {
    int  id;
    bool is_player;
    bool alive;
    bool inQ;
    int  hp;
    int  max_hp;
    int  damage;
    int  speed;
    int  stamina;
    int  max_stamina;
    bool isStunned;
    WeaponID inventory[INVENTORY_SIZE];
    WeaponID long_storage[MAX_LONG_STORAGE];
    WeaponID waiting_for;
    int      long_storage_count;
    pid_t    pid;
    pid_t    tid;
} Entity;

typedef struct {
    bool  solar_core_free;
    int   solar_core_holder;
    bool  lunar_blade_free;
    int   lunar_blade_holder;
    bool  eclipse_relic_exists;
    bool  eclipse_relic_free;
    int   eclipse_relic_holder;
    sem_t table_lock;
} ArtifactTable;

typedef struct {
    bool      ready;
    int       entity_id;
    ActionType type;
    int       target_id;
    WeaponID  weapon_used;
} PendingAction;

typedef enum {
    PHASE_INIT = 0,
    PHASE_RUNNING,
    PHASE_ULTIMATE_PAUSE,
    PHASE_GAME_OVER,
} GamePhase;

typedef enum {
    RESULT_NONE = 0,
    RESULT_WIN,
    RESULT_LOSE,
    RESULT_QUIT,
} GameResult;

typedef struct {
    sem_t         state_lock;
    sem_t         action_sem;
    sem_t         print_lock;

    GamePhase     phase;
    GameResult    result;
    int           kills;

    int           num_players;
    int           num_enemies;
    Entity        entities[MAX_ENTITIES];

    int           active_entity;
    bool          action_pending;
    int           processes_ready;

    ArtifactTable artifacts;
    PendingAction pending;

    char          log[32][128];
    int           log_head;
    int           log_count;

    int hp_player;
    int hp_enemy;
    int damage_player;
    int damage_enemy;
    int speed_player;
    int speed_enemy;
    int player_max_stamina;
    int enemy_max_stamina;

    WeaponID pending_drops[MAX_ENEMIES];
    int      pending_drop_count;

    pid_t         arbiter_pid;
    pid_t         hip_pid;
    pid_t         asp_pid;

} SharedState;

// finds continous free slots
static inline int find_contiguous(WeaponID* inv, int needed) {
    int start = -1, count = 0;
    for (int i = 0; i < INVENTORY_SIZE; i++) {
        if (inv[i] == WPN_NONE)
        {
            if (count == 0)
            {
                start = i;
            }
            count++;
            if (count == needed)
            {
                return start;
            }
        }
        else
        {
            count = 0;
            start = -1;
        }
    }
    return -1;
}

// counts free inventory slots
static inline int count_free_slots(WeaponID* inv) {
    int count = 0;
    for (int i = 0; i < INVENTORY_SIZE; i++)
        if (inv[i] == WPN_NONE)
        {
            count++;
        }
    return count;
}

// moves weapons to front side
static inline void compact_inventory(WeaponID* inv) {
    WeaponID compacted[INVENTORY_SIZE];
    for (int i = 0; i < INVENTORY_SIZE; i++) compacted[i] = WPN_NONE;
    int write = 0, i = 0;
    while (i < INVENTORY_SIZE) {
        if (inv[i] == WPN_NONE)
        {
            i++;
            continue;
        }
        WeaponID wpn = inv[i];
        int sz = WEAPON_TABLE[(int)wpn].slot_size;
        for (int j = 0; j < sz && write < INVENTORY_SIZE; j++)
            compacted[write++] = wpn;
        i += sz;
    }
    for (int i = 0; i < INVENTORY_SIZE; i++)
        inv[i] = compacted[i];
}

// collects weapons from inventory
static inline int collect_weapons(WeaponID* inv, WeaponID* out_wpns, int* out_sizes, int max_out) {
    int count = 0, i = 0;
    while (i < INVENTORY_SIZE && count < max_out) {
        if (inv[i] == WPN_NONE)
        {
            i++;
            continue;
        }
        WeaponID wpn = inv[i];
        int sz = WEAPON_TABLE[(int)wpn].slot_size;
        out_wpns[count]  = wpn;
        out_sizes[count] = sz;
        count++;
        i += sz;
    }
    return count;
}

// puts weapon using allocator logic
static inline bool smart_pickup(Entity* e, WeaponID wpn_id, int slot_size,
                                 WeaponID* lts, int* lts_count) {
    if (find_contiguous(e->inventory, slot_size) >= 0)
    {
        int pos = find_contiguous(e->inventory, slot_size);
        for (int i = pos; i < pos + slot_size; i++) e->inventory[i] = wpn_id;
        return true;
    }
    int free_slots = count_free_slots(e->inventory);
    if (free_slots >= slot_size)
    {
        compact_inventory(e->inventory);
        int pos = find_contiguous(e->inventory, slot_size);
        if (pos >= 0)
        {
            for (int i = pos; i < pos + slot_size; i++) e->inventory[i] = wpn_id;
            return true;
        }
    }
    WeaponID wpns[INVENTORY_SIZE];
    int sizes[INVENTORY_SIZE];
    int wpn_count = collect_weapons(e->inventory, wpns, sizes, INVENTORY_SIZE);

    // sorting the weapons
    for (int i = 0; i < wpn_count - 1; i++)
        for (int j = i + 1; j < wpn_count; j++)
            if (sizes[j] < sizes[i])
            {
                WeaponID tw = wpns[i]; wpns[i] = wpns[j]; wpns[j] = tw;
                int ts = sizes[i]; sizes[i] = sizes[j]; sizes[j] = ts;
            }

    
    for (int k = 0; k < wpn_count; k++) {
        WeaponID to_evict = wpns[k];
        int evict_size    = sizes[k];
        for (int i = 0; i < INVENTORY_SIZE; i++)
            if (e->inventory[i] == to_evict)
            {
                e->inventory[i] = WPN_NONE;
            }
        if (*lts_count < MAX_LONG_STORAGE)
        {
            lts[(*lts_count)++] = to_evict;
        }
        free_slots += evict_size;
        compact_inventory(e->inventory);
        if (free_slots >= slot_size)
        {
            int pos = find_contiguous(e->inventory, slot_size);
            if (pos >= 0)
            {
                for (int i = pos; i < pos + slot_size; i++) e->inventory[i] = wpn_id;
                return true;
            }
        }
    }
    return false;
}
