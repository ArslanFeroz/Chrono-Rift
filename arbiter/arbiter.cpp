// arbiter main game controller
#include <iostream>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <ctime>
#include <csignal>
#include <queue>
#include <sys/syscall.h>
#include <cerrno>
#include <algorithm>
#include "../shared/shared_state.h"
#include "../arbiter/render.h"
using namespace std;

SharedState* g_s = nullptr;
pid_t g_hip = -1;
pid_t g_asp = -1;
queue<Entity*> tick_q;

// prints current game state
void print_state(SharedState* s, queue<Entity*> q){
    sem_wait(&s->print_lock);
    int total = s->num_players + s->num_enemies;
    cout << "\n========== GAME STATE ==========\n";
    cout << "Kills: " << s->kills << "/" << TOTAL_KILLS_TO_WIN << "\n";
    cout << "\n--- Entities ---\n";
    for (int i = 0; i < total; i++){
        Entity& e = s->entities[i];
        if (!e.alive)
        {
            continue;
        }
        std::string entityType;
        if (e.is_player)
        {
            entityType = "Player";
        }
        else
        {
            entityType = "Enemy ";
        }

        std::string queueText;
        if (e.inQ)
        {
            queueText = "  [IN QUEUE]";
        }
        else
        {
            queueText = "";
        }

        cout << entityType
             << " [" << e.id << "]"
             << "  HP: "      << e.hp      << "/" << e.max_hp
             << "  Stamina: " << e.stamina << "/" << e.max_stamina
             << "  Speed: "   << e.speed
             << queueText
             << "\n";
    }
    cout << "\n--- Queue (FIFO order) ---\n";
    if (q.empty())
    {
        cout << "  (empty)\n";
    }
    int pos = 1;
    while (!q.empty()){
        Entity* e = q.front(); q.pop();
        std::string queueType;
        if (e->is_player)
        {
            queueType = "Player";
        }
        else
        {
            queueType = "Enemy ";
        }

        cout << "  " << pos++ << ". "
             << queueType
             << " [" << e->id << "]"
             << "  Stamina: " << e->stamina << "/" << e->max_stamina << "\n";
    }
    cout << "-------------INVENTORY AND LONG STORAGE-----------------\n";
    for (int i = 0; i < s->num_players; i++){
        Entity& e = s->entities[i];
        cout << "-------Player " << e.id << " ---------\n";
        cout << "-------INVENTORY--------\n";
        for (int j = 0; j < INVENTORY_SIZE; j++){
            if (e.inventory[j] == WPN_NONE)
            {
                continue;
            }
            cout << WEAPON_TABLE[e.inventory[j]].name << "\n";
            j += WEAPON_TABLE[e.inventory[j]].slot_size - 1;
        }
        cout << "--------LONG STORAGE ------\n";
        for (int j = 0; j < e.long_storage_count; j++){
            if (e.long_storage[j] == WPN_NONE)
            {
                continue;
            }
            cout << WEAPON_TABLE[e.long_storage[j]].name << "\n";
        }
    }
    cout << "=================================\n\n";
    sem_post(&s->print_lock);
}

// extracts last digits from roll
int digit_extractor(int num, int from){
    int power = 1;
    for (int i = 0; i < num; i++) power *= 10;
    return from % power;
}

// converts char array to int
int str_to_int(char arr[]) {
    int result = 0, i = 0, sign = 1;
    if (arr[0] == '-')
    {
        sign = -1;
        i++;
    }
    for (; arr[i] != '\0'; i++) {
        if (arr[i] < '0' || arr[i] > '9')
        {
            return -1;
        }
        result = result * 10 + (arr[i] - '0');
    }
    return sign * result;
}

// handles quit signal
void handle_sigterm(int){
    if (g_s)
    {
        g_s->phase = PHASE_GAME_OVER;
        g_s->result = RESULT_QUIT;
    }
}

// ends ultimate pause signal
void handle_sigalrm(int)
{
    if (g_s)
    {
        if (g_asp > 0)
        {
            kill(g_asp, SIGCONT);
        }

        g_s->phase = PHASE_RUNNING;
    }
}

// cleans child process exit
void handle_sigchld(int){
    int status;
    waitpid(-1, &status, WNOHANG);
}

// reads and sets start values
void extract_args(int argc, char* args[], SharedState*& s){
    if (argc < 3)
    {
        cout << "Not enough arguments\n";
        munmap(s, sizeof(SharedState));
        exit(1);
    }
    int roll_number = str_to_int(args[1]);
    int num_players = str_to_int(args[2]);
    if (roll_number == -1 || num_players == -1)
    {
        cout << "Invalid Input\n";
        munmap(s, sizeof(SharedState));
        exit(1);
    }
    if (num_players < 1 || num_players > 4)
    {
        cout << "Invalid Selection of players\n";
        munmap(s, sizeof(SharedState));
        exit(1);
    }

    srand(roll_number);

    int num_enemies    = 2 + ((roll_number / 10 + roll_number % 100 + num_players * 3) % 8);
    int hp_player      = roll_number + rand() % 901 + 100;
    int hp_enemy       = digit_extractor(2, roll_number) + rand() % 151 + 50;
    int damage_player  = digit_extractor(1, roll_number) + 10;
    int damage_enemy   = (digit_extractor(2, roll_number) / 10) % 10 + 10;
    int speed_player   = 100 / num_players;
    int speed_enemy    = rand() % 21 + 10;

    sem_wait(&s->state_lock);
    s->num_players      = num_players;
    s->num_enemies      = num_enemies;
    s->hp_enemy         = hp_enemy;
    s->hp_player        = hp_player;
    s->damage_enemy     = damage_enemy;
    s->damage_player    = damage_player;
    s->speed_enemy      = speed_enemy;
    s->speed_player     = speed_player;
    s->player_max_stamina = 100;
    s->enemy_max_stamina  = 150;
    sem_post(&s->state_lock);
}

// gives starting weapons to players
void assign_starting_weapons(SharedState*& s){
    int num_players = s->num_players;

    WeaponID regular_weapons[] = {
        WPN_VENOM_DAGGER, WPN_SPLINTER_STICK, WPN_FROSTBOW,
        WPN_OBSIDIAN_AXE, WPN_THUNDERSTAFF, WPN_IRON_HALBERD
    };
    int regular_count = 6;

    if (num_players == 1)
    {

        smart_pickup(&s->entities[0], WPN_SOLAR_CORE, SOLAR_CORE_SLOT,
                     s->entities[0].long_storage, &s->entities[0].long_storage_count);
        smart_pickup(&s->entities[0], WPN_LUNAR_BLADE, LUNAR_BLADE_SLOT,
                     s->entities[0].long_storage, &s->entities[0].long_storage_count);

        sem_wait(&s->artifacts.table_lock);
        s->artifacts.solar_core_free    = false;
        s->artifacts.solar_core_holder  = 0;
        s->artifacts.lunar_blade_free   = false;
        s->artifacts.lunar_blade_holder = 0;
        sem_post(&s->artifacts.table_lock);

        snprintf(s->log[s->log_head % 32], 128, "[INIT] Player 0 starts with Solar Core + Lunar Blade");
        s->log_head++;
        return;
    }

    int solar_player = rand() % num_players;
    int lunar_player;
    do
    {
        lunar_player = rand() % num_players;
    } while (lunar_player == solar_player);

    smart_pickup(&s->entities[solar_player], WPN_SOLAR_CORE, SOLAR_CORE_SLOT,
                 s->entities[solar_player].long_storage,
                 &s->entities[solar_player].long_storage_count);
    sem_wait(&s->artifacts.table_lock);
    s->artifacts.solar_core_free   = false;
    s->artifacts.solar_core_holder = solar_player;
    sem_post(&s->artifacts.table_lock);
    snprintf(s->log[s->log_head % 32], 128, "[INIT] Player %d starts with Solar Core", solar_player);
    s->log_head++;

    smart_pickup(&s->entities[lunar_player], WPN_LUNAR_BLADE, LUNAR_BLADE_SLOT,
                 s->entities[lunar_player].long_storage,
                 &s->entities[lunar_player].long_storage_count);
    sem_wait(&s->artifacts.table_lock);
    s->artifacts.lunar_blade_free   = false;
    s->artifacts.lunar_blade_holder = lunar_player;
    sem_post(&s->artifacts.table_lock);
    snprintf(s->log[s->log_head % 32], 128, "[INIT] Player %d starts with Lunar Blade", lunar_player);
    s->log_head++;

    s->entities[solar_player].waiting_for = WPN_LUNAR_BLADE;
    s->entities[lunar_player].waiting_for = WPN_SOLAR_CORE;

    for (int i = 0; i < num_players; i++){

        bool has_weapon[10] = {false};
        for (int j = 0; j < INVENTORY_SIZE; j++)
            if (s->entities[i].inventory[j] != WPN_NONE)
                has_weapon[(int)s->entities[i].inventory[j]] = true;

        WeaponID regular_weapons[] = {
            WPN_VENOM_DAGGER, WPN_SPLINTER_STICK, WPN_FROSTBOW,
            WPN_OBSIDIAN_AXE, WPN_THUNDERSTAFF, WPN_IRON_HALBERD
        };
        int regular_count = 6;

        // shuffling the weapons table
        for (int k = regular_count - 1; k > 0; k--){
            int j = rand() % (k + 1);
            WeaponID tmp = regular_weapons[k];
            regular_weapons[k] = regular_weapons[j];
            regular_weapons[j] = tmp;
        }

        int free_slots = count_free_slots(s->entities[i].inventory);

        for (int k = 0; k < regular_count && free_slots >= 2; k++){
            WeaponID wpn = regular_weapons[k];
            int sz = WEAPON_TABLE[(int)wpn].slot_size;

            if (has_weapon[(int)wpn])
            {
                continue;
            }

            if (sz > free_slots)
            {
                continue;
            }

            smart_pickup(&s->entities[i], wpn, sz,
                         s->entities[i].long_storage,
                         &s->entities[i].long_storage_count);

            has_weapon[(int)wpn] = true;
            free_slots = count_free_slots(s->entities[i].inventory);
        }
    }
    snprintf(s->log[s->log_head % 32], 128, "[INIT] Starting weapons assigned");
    s->log_head++;
}

// creates shared memory area
void create_shared_mem(SharedState*& s){
    shm_unlink(SHM_NAME);
    int fd = shm_open(SHM_NAME, O_CREAT|O_RDWR, 0666);
    if (fd == -1)
    {
        perror("shm_open failed");
        exit(1);
    }
    ftruncate(fd, sizeof(SharedState));
    s = (SharedState*) mmap(NULL, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    memset(s, 0, sizeof(SharedState));
}

// checks win lose states
bool check_game_over(SharedState* s){

    if (s->kills >= TOTAL_KILLS_TO_WIN)
    {
        s->phase = PHASE_GAME_OVER;
        s->result = RESULT_WIN;
        return true;
    }

    bool any_enemy_alive = false;
    for (int i = s->num_players; i < s->num_players + s->num_enemies; i++){
        if (s->entities[i].alive)
        {
            any_enemy_alive = true;
            break;
        }
    }
    if (!any_enemy_alive)
    {
        s->phase = PHASE_GAME_OVER;
        s->result = RESULT_WIN;
        return true;
    }

    bool any_player_alive = false;
    for (int i = 0; i < s->num_players; i++){
        if (s->entities[i].alive)
        {
            any_player_alive = true;
            break;
        }
    }
    if (!any_player_alive)
    {
        s->phase = PHASE_GAME_OVER;
        s->result = RESULT_LOSE;
        return true;
    }

    return false;
}

// removes one entity from queue
void removeElement(queue<Entity*>& q, int target_id){
    queue<Entity*> temp;
    while (!q.empty()){
        if (q.front()->id != target_id)
        {
            temp.push(q.front());
        }
        q.pop();
    }
    q = temp;
}

// removes enemies during ultimate
void removeEnemiesFromQueue(queue<Entity*>& q){
    queue<Entity*> temp;
    while (!q.empty()){
        Entity* e = q.front();
        q.pop();
        if (e->is_player)
        {
            temp.push(e);
        }
        else
        {
            e->inQ = false;
        }
    }
    q = temp;
}

// sends stun signal to target
void apply_stun(int destination, SharedState*& s){
    pid_t target_pid = s->entities[destination].pid;
    pid_t target_tid = s->entities[destination].tid;

    sem_wait(&s->print_lock);
    cout << "[STUN] Entity " << destination << " stunned for " << STUN_DURATION << " seconds\n";
    sem_post(&s->print_lock);

    s->entities[destination].isStunned = true;
    if (syscall(SYS_tgkill, target_pid, target_tid, SIGUSR1) == -1)
    {
        perror("tgkill failed");
    }
}

// releases artifact back to world
void release_artifact_from_entity(int entity_id, WeaponID artifact, SharedState*& s){

    for (int k = 0; k < INVENTORY_SIZE; k++)
        if (s->entities[entity_id].inventory[k] == artifact)
            s->entities[entity_id].inventory[k] = WPN_NONE;

    sem_wait(&s->artifacts.table_lock);
    if (artifact == WPN_SOLAR_CORE)
    {
        s->artifacts.solar_core_free   = true;
        s->artifacts.solar_core_holder = -1;
    }
    else if (artifact == WPN_LUNAR_BLADE)
    {
        s->artifacts.lunar_blade_free   = true;
        s->artifacts.lunar_blade_holder = -1;
    }
    else if (artifact == WPN_ECLIPSE_RELIC)
    {
        s->artifacts.eclipse_relic_free   = true;
        s->artifacts.eclipse_relic_holder = -1;
    }
    sem_post(&s->artifacts.table_lock);

    if (s->pending_drop_count < MAX_ENEMIES)
        s->pending_drops[s->pending_drop_count++] = artifact;

    snprintf(s->log[s->log_head % 32], 128,
        "[RELEASE] Entity %d released %s — now available as world drop",
        entity_id, WEAPON_TABLE[(int)artifact].name);
    s->log_head++;
}

// applies action in arbiter only
void apply_action(PendingAction* pa, SharedState*& s){
    if (!pa->ready)
    {
        return;
    }

    int source      = pa->entity_id;
    int destination = pa->target_id;

    if (pa->type == ACTION_ATTACK_STRIKE || pa->type == ACTION_ATTACK_STUN)
    {
        s->entities[destination].hp -= s->entities[source].damage;

        if (s->entities[destination].hp <= 0)
        {
            s->entities[destination].hp    = 0;
            s->entities[destination].alive = false;
            if (!s->entities[destination].is_player)
            {
                s->kills++;
            }

            for (int k = 0; k < INVENTORY_SIZE; k++){
                WeaponID held = s->entities[destination].inventory[k];
                if (held == WPN_SOLAR_CORE || held == WPN_LUNAR_BLADE || held == WPN_ECLIPSE_RELIC)
                {
                    release_artifact_from_entity(destination, held, s);
                    break;
                }
            }

            bool enemy_has_weapon = false;
            for (int k = 0; k < INVENTORY_SIZE; k++)
                if (s->entities[destination].inventory[k] != WPN_NONE)
                {
                    enemy_has_weapon = true;
                    break;
                }
            for (int k = 0; k < s->entities[destination].long_storage_count; k++)
                if (s->entities[destination].long_storage[k] != WPN_NONE)
                {
                    enemy_has_weapon = true;
                    break;
                }

            if (!enemy_has_weapon && rand() % 2 == 0 && s->pending_drop_count < MAX_ENEMIES)
            {
                WeaponID drop_options[] = { WPN_VENOM_DAGGER, WPN_SPLINTER_STICK, WPN_FROSTBOW,
                                            WPN_OBSIDIAN_AXE, WPN_THUNDERSTAFF, WPN_IRON_HALBERD };
                WeaponID dropped = drop_options[rand() % 6];
                s->pending_drops[s->pending_drop_count++] = dropped;
                snprintf(s->log[s->log_head % 32], 128,
                    "[DROP] Enemy %d dropped %s!", destination, WEAPON_TABLE[(int)dropped].name);
                s->log_head++;
            }

            if (s->entities[destination].inQ)
            {
                removeElement(tick_q, destination);
                s->entities[destination].inQ = false;
            }
        }
        else
        {
            if (pa->type == ACTION_ATTACK_STUN)
            {
                apply_stun(destination, s);
            }
            if (pa->type == ACTION_ATTACK_STRIKE && !s->entities[destination].is_player)
                if (rand() % 100 < 20)
                {
                    apply_stun(destination, s);
                }
        }
        s->entities[source].stamina = 0;
    }
    else if (pa->type == ACTION_ATTACK_EXHAUST)
    {
        s->entities[destination].stamina -= s->entities[source].damage;
        s->entities[destination].stamina  = max(0, s->entities[destination].stamina);
        s->entities[source].stamina = 0;
        if (s->entities[destination].inQ)
        {
            removeElement(tick_q, destination);
            s->entities[destination].inQ = false;
        }
    }
    else if (pa->type == ACTION_USE_WEAPON)
    {
        WeaponID weapon = pa->weapon_used;
        if (weapon == WPN_NONE)
        {
            s->entities[source].stamina /= 2;
            return;
        }

        int wpn_damage = -1;
        char wpn_name[32];
        for (int i = 0; i < 10; i++)
            if (WEAPON_TABLE[i].id == weapon)
            {
                wpn_damage = WEAPON_TABLE[i].damage;
                strcpy(wpn_name, WEAPON_TABLE[i].name);
            }

        s->entities[destination].hp -= wpn_damage;

        if (s->entities[destination].hp <= 0)
        {
            s->entities[destination].hp    = 0;
            s->entities[destination].alive = false;
            if (s->entities[destination].inQ)
            {
                removeElement(tick_q, destination);
                s->entities[destination].inQ = false;
            }
            if (!s->entities[destination].is_player)
            {
                s->kills++;
            }

            for (int k = 0; k < INVENTORY_SIZE; k++){
                WeaponID held = s->entities[destination].inventory[k];
                if (held == WPN_SOLAR_CORE || held == WPN_LUNAR_BLADE || held == WPN_ECLIPSE_RELIC)
                {
                    release_artifact_from_entity(destination, held, s);
                    break;
                }
            }

            bool enemy_has_weapon = false;
            for (int k = 0; k < INVENTORY_SIZE; k++)
                if (s->entities[destination].inventory[k] != WPN_NONE)
                {
                    enemy_has_weapon = true;
                    break;
                }
            for (int k = 0; k < s->entities[destination].long_storage_count; k++)
                if (s->entities[destination].long_storage[k] != WPN_NONE)
                {
                    enemy_has_weapon = true;
                    break;
                }

            if (!enemy_has_weapon && rand() % 2 == 0 && s->pending_drop_count < MAX_ENEMIES)
            {
                WeaponID drop_options[] = { WPN_VENOM_DAGGER, WPN_SPLINTER_STICK, WPN_FROSTBOW,
                                            WPN_OBSIDIAN_AXE, WPN_THUNDERSTAFF, WPN_IRON_HALBERD };
                WeaponID dropped = drop_options[rand() % 6];
                s->pending_drops[s->pending_drop_count++] = dropped;
                snprintf(s->log[s->log_head % 32], 128,
                    "[DROP] Enemy %d dropped %s!", destination, WEAPON_TABLE[(int)dropped].name);
                s->log_head++;
            }
        }
        else
        {
            if (weapon == WPN_SOLAR_CORE && rand() % 100 < 20)
            {
                apply_stun(destination, s);
            }
        }
        s->entities[source].stamina = 0;
    }
    else if (pa->type == ACTION_SWAP_IN)
    {
        WeaponID wpn = pa->weapon_used;
        Entity& e = s->entities[source];
        if (wpn == WPN_NONE || e.long_storage_count == 0)
        {
            e.stamina /= 2;
            return;
        }
        bool found = false;
        for (int i = 0; i < e.long_storage_count; i++)
        {
            if (e.long_storage[i] == wpn)
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            e.stamina /= 2;
            return;
        }
        for (int i = 0; i < e.long_storage_count; i++){
            if (e.long_storage[i] == wpn)
            {
                for (int j = i; j < e.long_storage_count - 1; j++) e.long_storage[j] = e.long_storage[j+1];
                e.long_storage[--e.long_storage_count] = WPN_NONE;
                break;
            }
        }
        smart_pickup(&e, wpn, WEAPON_TABLE[(int)wpn].slot_size, e.long_storage, &e.long_storage_count);
        snprintf(s->log[s->log_head % 32], 128, "[SWAP IN] Player %d swapped in %s", source, WEAPON_TABLE[(int)wpn].name);
        s->log_head++;
        e.stamina = 0;
    }
    else if (pa->type == ACTION_HEAL)
    {
        int heal_amount = (s->entities[source].max_hp * 10) / 100;
        s->entities[source].hp = min(s->entities[source].hp + heal_amount, s->entities[source].max_hp);
        s->entities[source].stamina = 0;
    }
    else if (pa->type == ACTION_SKIP)
    {
        s->entities[source].stamina /= 2;
    }
    else if (pa->type == ACTION_ULTIMATE)
    {
        bool has_solar = false, has_lunar = false;
        for (int i = 0; i < INVENTORY_SIZE; i++){
            if (s->entities[source].inventory[i] == WPN_SOLAR_CORE)
            {
                has_solar = true;
            }
            if (s->entities[source].inventory[i] == WPN_LUNAR_BLADE)
            {
                has_lunar = true;
            }
        }

        if (has_solar && has_lunar)
        {
            sem_wait(&s->print_lock);
            cout << "In the ULTIMATE PAUSE SECTION\n";
            cout << "[ULTIMATE] Suspending ASP for " << ULTIMATE_PAUSE << " seconds...\n";
            sem_post(&s->print_lock);

            if (kill(s->asp_pid, SIGSTOP) == -1)
            {
                perror("SIGSTOP to ASP failed");
            }

            removeEnemiesFromQueue(tick_q);

            s->phase = PHASE_ULTIMATE_PAUSE;
            s->active_entity = -1;
            s->action_pending = false;
            alarm(ULTIMATE_PAUSE);
            s->entities[source].stamina = 0;
            s->entities[source].waiting_for = WPN_NONE;

            snprintf(s->log[s->log_head % 32], 128,
                     "[ULTIMATE] Player %d triggered Ultimate Ability. ASP paused for %d seconds",
                     source, ULTIMATE_PAUSE);
            s->log_head++;
        }
        else
        {
            if (has_solar && !has_lunar)
            {
                s->entities[source].waiting_for = WPN_LUNAR_BLADE;
                snprintf(s->log[s->log_head % 32], 128,
                         "[ULTIMATE FAILED] Player %d has Solar Core but needs Lunar Blade", source);
            }
            else if (has_lunar && !has_solar)
            {
                s->entities[source].waiting_for = WPN_SOLAR_CORE;
                snprintf(s->log[s->log_head % 32], 128,
                         "[ULTIMATE FAILED] Player %d has Lunar Blade but needs Solar Core", source);
            }
            else
            {
                s->entities[source].waiting_for = WPN_NONE;
                snprintf(s->log[s->log_head % 32], 128,
                         "[ULTIMATE FAILED] Player %d has neither required artifact", source);
            }
            s->log_head++;
            s->entities[source].stamina /= 2;
        }
    }
    else if (pa->type == ACTION_PICKUP_ECLIPSE)
    {
        sem_wait(&s->artifacts.table_lock);
        if (s->artifacts.eclipse_relic_exists && s->artifacts.eclipse_relic_free)
        {
            bool placed = smart_pickup(&s->entities[source], WPN_ECLIPSE_RELIC, 5,
                                        s->entities[source].long_storage,
                                        &s->entities[source].long_storage_count);
            if (placed)
            {
                s->artifacts.eclipse_relic_free   = false;
                s->artifacts.eclipse_relic_holder = source;
                snprintf(s->log[s->log_head % 32], 128, "[ARTIFACT] Player %d picked up Eclipse Relic!", source);
                s->log_head++;
            }
        }
        sem_post(&s->artifacts.table_lock);
        s->entities[source].stamina = 0;
    }
}

// checks artifact circular wait
void* deadlock_monitor(void* arg){
    SharedState* s = (SharedState*)arg;
    while (s->phase != PHASE_GAME_OVER){
        sleep(1);

        sem_wait(&s->state_lock);
        sem_wait(&s->artifacts.table_lock);

        int sc_holder = s->artifacts.solar_core_holder;
        int lb_holder = s->artifacts.lunar_blade_holder;
        int total     = s->num_players + s->num_enemies;

        for (int i = 0; i < total && s->phase != PHASE_GAME_OVER; i++){
            if (!s->entities[i].alive)
            {
                continue;
            }
            if (s->entities[i].waiting_for == WPN_NONE)
            {
                continue;
            }

            WeaponID i_wants = s->entities[i].waiting_for;
            int holder = -1;
            if (i_wants == WPN_SOLAR_CORE)
            {
                holder = sc_holder;
            }
            if (i_wants == WPN_LUNAR_BLADE)
            {
                holder = lb_holder;
            }
            if (i_wants == WPN_ECLIPSE_RELIC)
            {
                holder = s->artifacts.eclipse_relic_holder;
            }

            if (holder == -1 || holder == i)
            {
                continue;
            }
            if (!s->entities[holder].alive)
            {
                continue;
            }

            WeaponID holder_wants = s->entities[holder].waiting_for;
            if (holder_wants == WPN_NONE)
            {
                continue;
            }

            bool i_holds_what_holder_wants = false;
            if (holder_wants == WPN_SOLAR_CORE   && sc_holder == i)
            {
                i_holds_what_holder_wants = true;
            }
            if (holder_wants == WPN_LUNAR_BLADE  && lb_holder == i)
            {
                i_holds_what_holder_wants = true;
            }
            if (holder_wants == WPN_ECLIPSE_RELIC && s->artifacts.eclipse_relic_holder == i)
            {
                i_holds_what_holder_wants = true;
            }

            if (i_holds_what_holder_wants)
            {

                WeaponID i_holds = WPN_NONE;
                if (sc_holder == i)
                {
                    i_holds = WPN_SOLAR_CORE;
                }
                else if (lb_holder == i)
                {
                    i_holds = WPN_LUNAR_BLADE;
                }
                else if (s->artifacts.eclipse_relic_holder == i)
                {
                    i_holds = WPN_ECLIPSE_RELIC;
                }

                if (i_holds != WPN_NONE)
                {

                    if (i_holds == WPN_SOLAR_CORE)
                    {
                        s->artifacts.solar_core_free = true;
                        s->artifacts.solar_core_holder = -1;
                        sc_holder = -1;
                    }
                    else if (i_holds == WPN_LUNAR_BLADE)
                    {
                        s->artifacts.lunar_blade_free = true;
                        s->artifacts.lunar_blade_holder = -1;
                        lb_holder = -1;
                    }
                    else
                    {
                        s->artifacts.eclipse_relic_free = true;
                        s->artifacts.eclipse_relic_holder = -1;
                    }

                    for (int k = 0; k < INVENTORY_SIZE; k++)
                        if (s->entities[i].inventory[k] == i_holds)
                            s->entities[i].inventory[k] = WPN_NONE;

                    s->entities[i].waiting_for      = WPN_NONE;
                    s->entities[holder].waiting_for = WPN_NONE;

                    if (s->pending_drop_count < MAX_ENEMIES)
                        s->pending_drops[s->pending_drop_count++] = i_holds;

                    snprintf(s->log[s->log_head % 32], 128,
                        "[DEADLOCK] Entity %d forced to release %s — available as world drop",
                        i, WEAPON_TABLE[(int)i_holds].name);
                    s->log_head++;
                }
            }
        }
        sem_post(&s->artifacts.table_lock);
        sem_post(&s->state_lock);
    }
    return nullptr;
}

// spawns eclipse relic later
void* eclipse_spawner(void* arg){
    SharedState* s = (SharedState*)arg;
    sleep(30);
    if (s->phase == PHASE_GAME_OVER)
    {
        return nullptr;
    }

    sem_wait(&s->state_lock);
    sem_wait(&s->artifacts.table_lock);
    s->artifacts.eclipse_relic_exists = true;
    s->artifacts.eclipse_relic_free   = true;
    s->artifacts.eclipse_relic_holder = -1;
    snprintf(s->log[s->log_head % 32], 128, "[ARTIFACT] Eclipse Relic has appeared in the battlefield!");
    s->log_head++;
    sem_post(&s->artifacts.table_lock);
    sem_post(&s->state_lock);
    return nullptr;
}

// main stamina scheduler loop
void game_loop(SharedState* s){
    int total = s->num_players + s->num_enemies;

    while (s->phase == PHASE_RUNNING || s->phase == PHASE_ULTIMATE_PAUSE){
        usleep(20000);
        sem_wait(&s->state_lock);
        if (check_game_over(s))
        {
            sem_post(&s->state_lock);
            break;
        }

        if (s->phase == PHASE_ULTIMATE_PAUSE)
        {
            removeEnemiesFromQueue(tick_q);
        }

        // ticking system
        for (int i = 0; i < total; i++){
            Entity& e = s->entities[i];
            if (!e.alive || e.inQ)
            {
                continue;
            }
            if (s->phase == PHASE_ULTIMATE_PAUSE && !e.is_player)
            {
                continue;
            }

            e.stamina += e.speed;
            if (e.stamina >= e.max_stamina)
            {
                e.stamina = e.max_stamina;
                e.inQ     = true;
                tick_q.push(&e);
            }
        }

        if (s->action_pending)
        {
            sem_post(&s->state_lock);
            continue;
        }
        if (tick_q.empty())
        {
            sem_post(&s->state_lock);
            continue;
        }

        if (s->phase == PHASE_ULTIMATE_PAUSE)
        {
            queue<Entity*> only_players;
            while (!tick_q.empty()){
                Entity* queued = tick_q.front();
                tick_q.pop();
                if (queued->is_player)
                {
                    only_players.push(queued);
                }
                else
                {
                    queued->inQ = false;
                }
            }
            tick_q = only_players;
            if (tick_q.empty())
            {
                sem_post(&s->state_lock);
                continue;
            }
        }

        s->active_entity = -1;
        int actor_idx = tick_q.front()->id;
        tick_q.pop();

        if (!s->entities[actor_idx].alive)
        {
            s->entities[actor_idx].inQ = false;
            sem_post(&s->state_lock);
            continue;
        }

        if (s->phase == PHASE_ULTIMATE_PAUSE && !s->entities[actor_idx].is_player)
        {
            s->entities[actor_idx].inQ = false;
            sem_post(&s->state_lock);
            continue;
        }

        if (s->entities[actor_idx].isStunned)
        {
            sem_wait(&s->print_lock);
            cout << "Entity at index " << actor_idx << " was stunned, skipping its turn\n";
            sem_post(&s->print_lock);

            s->entities[actor_idx].inQ = false;
            s->entities[actor_idx].stamina = s->entities[actor_idx].max_stamina / 2;
            sem_post(&s->state_lock);
            continue;
        }

        s->active_entity  = actor_idx;
        s->action_pending = true;
        s->pending.ready  = false;
        Entity actor = s->entities[actor_idx];

        print_state(s, tick_q);
        sem_post(&s->state_lock);

        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        if (actor.is_player)
        {
            ts.tv_sec += 30;
        }
        else
        {
            ts.tv_sec += NPC_TURN_TIMEOUT;
        }

        int wait_result;
        do {
            wait_result = sem_timedwait(&s->action_sem, &ts);
        } while (wait_result == -1 && errno == EINTR && s->phase != PHASE_GAME_OVER);

        if (wait_result == 0)
        {
            sem_wait(&s->state_lock);
            apply_action(&s->pending, s);
            s->pending.ready = false;
            s->entities[actor_idx].inQ = false;
            s->action_pending = false;
            s->active_entity  = -1;
            check_game_over(s);
            sem_post(&s->state_lock);
        }
        else
        {
            sem_wait(&s->state_lock);
            s->entities[actor.id].stamina = s->entities[actor.id].max_stamina / 2;
            s->entities[actor_idx].inQ = false;
            s->action_pending = false;
            s->active_entity  = -1;
            snprintf(s->log[s->log_head % 32], 128,
                     "[TIMEOUT] Entity %d submitted no action. Treated as Skip", actor.id);
            s->log_head++;
            sem_post(&s->state_lock);
        }
    }
}

// starts arbiter and child processes
int main(int argc, char* args[]){
    signal(SIGTERM, handle_sigterm);
    signal(SIGALRM, handle_sigalrm);
    signal(SIGCHLD, handle_sigchld);

    SharedState* s = nullptr;
    create_shared_mem(s);
    s->active_entity      = -1;
    s->action_pending     = false;
    s->processes_ready    = 0;
    s->pending_drop_count = 0;
    g_s = s;

    sem_init(&s->state_lock, 1, 1);
    sem_init(&s->action_sem, 1, 0);
    sem_init(&s->print_lock, 1, 1);

    cout << "Shared Memory created successfully\n";
    s->arbiter_pid = getpid();

    extract_args(argc, args, s);

    sem_init(&s->artifacts.table_lock, 1, 1);
    s->artifacts.solar_core_free      = true;
    s->artifacts.solar_core_holder    = -1;
    s->artifacts.lunar_blade_free     = true;
    s->artifacts.lunar_blade_holder   = -1;
    s->artifacts.eclipse_relic_exists = false;
    s->artifacts.eclipse_relic_free   = true;
    s->artifacts.eclipse_relic_holder = -1;

    pthread_t render_tid;
    pthread_create(&render_tid, nullptr, sfml_render_thread, s);

    pthread_t deadlock_tid;
    pthread_create(&deadlock_tid, nullptr, deadlock_monitor, s);
    pthread_detach(deadlock_tid);

    pthread_t eclipse_tid;
    pthread_create(&eclipse_tid, nullptr, eclipse_spawner, s);
    pthread_detach(eclipse_tid);

    s->phase = PHASE_RUNNING;

    pid_t hip = fork();
    if (hip == 0)
    {
        execl("./bin/hip", "hip", nullptr);
        perror("execl hip");
        exit(1);
    }
    s->hip_pid = hip;
    g_hip = hip;

    pid_t asp = fork();
    if (asp == 0)
    {
        execl("./bin/asp", "asp", nullptr);
        perror("execl asp");
        exit(1);
    }
    s->asp_pid = asp;
    g_asp = asp;

    cout << "Waiting for HIP and ASP to initialize entities...\n";
    while (s->processes_ready < 2)
    {
        usleep(10000);
    }
    cout << "All entities ready\n";

    assign_starting_weapons(s);
    cout << "Starting weapons assigned, starting game loop\n";

    game_loop(s);

    const char* msg;
    if (s->result == RESULT_WIN)
    {
        msg = "YOU WIN!";
    }
    else if (s->result == RESULT_LOSE)
    {
        msg = "GAME OVER";
    }
    else
    {
        msg = "QUIT";
    }
    cout << "\n=== " << msg << " | Kills: " << s->kills << " ===\n";

    pthread_join(render_tid, nullptr);

    kill(hip, SIGTERM);
    kill(asp, SIGTERM);
    waitpid(hip, nullptr, 0);
    waitpid(asp, nullptr, 0);

    sem_destroy(&s->state_lock);
    sem_destroy(&s->action_sem);
    sem_destroy(&s->print_lock);
    sem_destroy(&s->artifacts.table_lock);
    munmap(s, sizeof(SharedState));
    shm_unlink(SHM_NAME);
}
