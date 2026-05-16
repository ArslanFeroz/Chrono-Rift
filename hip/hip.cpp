// human input process code
#include <iostream>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <pthread.h>
#include <csignal>
#include <termios.h>
#include <sys/syscall.h>
#include "../shared/shared_state.h"

using namespace std;

SharedState* s = nullptr;

// data given to player thread
struct player_thread_arg
{
    int id;
    SharedState* s;
};

// converts char array to int
int str_to_int(char arr[]) {
    int result = 0, i = 0;
    if (arr[0] == '-')
    {
        i++;
    }
    for (; arr[i] != '\0'; i++) {
        if (arr[i] < '0' || arr[i] > '9')
        {
            return -1;
        }
        result = result * 10 + (arr[i] - '0');
    }
    return result;
}

// cleans hip on close
void handle_sigterm(int)
{
    if (s)
    {
        munmap(s, sizeof(SharedState));
    }
    exit(0);
}

// pauses player on stun
void handle_sigusr1(int)
{
    sleep(STUN_DURATION);
}

// connects hip with shared memory
void connect_to_shared_mem(){
    int fd = shm_open(SHM_NAME, O_RDWR, 0666);
    if (fd == -1)
    {
        perror("shm_open failed in HIP");
        exit(1);
    }
    s = (SharedState*) mmap(NULL, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
}

// runs one player input thread
void* player_thread(void* args){
    player_thread_arg* arg = (player_thread_arg*) args;
    int index = arg->id;
    SharedState* s = arg->s;

    s->entities[index].tid = (pid_t)syscall(SYS_gettid);
    sem_wait(&s->print_lock);
    cout << "Player at index: " << index << " initialized successfully\n";
    sem_post(&s->print_lock);

    while (s->phase != PHASE_GAME_OVER && s->entities[index].alive){

        if (s->entities[index].isStunned)
        {
            s->entities[index].isStunned = false;
        }

        if (s->active_entity != index)
        {
            usleep(50000);
            continue;
        }

        tcflush(STDIN_FILENO, TCIFLUSH);        // very important, other wise leftover inputs will also be read

        while (s->pending_drop_count > 0){
            sem_wait(&s->state_lock);
            WeaponID d = s->pending_drops[0];

            for (int k = 0; k < s->pending_drop_count - 1; k++)
                s->pending_drops[k] = s->pending_drops[k+1];
            s->pending_drop_count--;
            sem_post(&s->state_lock);

            sem_wait(&s->print_lock);
            cout << "\n[DROP] " << WEAPON_TABLE[(int)d].name
                 << " (DMG:" << WEAPON_TABLE[(int)d].damage
                 << " Slots:" << WEAPON_TABLE[(int)d].slot_size
                 << ") is available! Pick up? (y/n): ";
            cout.flush();
            char ans[4];
            cin.getline(ans, sizeof(ans));
            sem_post(&s->print_lock);

            sem_wait(&s->state_lock);
            if (ans[0] == 'y' || ans[0] == 'Y')
            {
                smart_pickup(&s->entities[index], d,
                             WEAPON_TABLE[(int)d].slot_size,
                             s->entities[index].long_storage,
                             &s->entities[index].long_storage_count);
                snprintf(s->log[s->log_head % 32], 128,
                    "[PICKUP] Player %d picked up %s", index, WEAPON_TABLE[(int)d].name);
                s->log_head++;

                if (d == WPN_SOLAR_CORE)
                {
                    s->artifacts.solar_core_free   = false;
                    s->artifacts.solar_core_holder = index;
                }
                else if (d == WPN_LUNAR_BLADE)
                {
                    s->artifacts.lunar_blade_free   = false;
                    s->artifacts.lunar_blade_holder = index;
                }
                else if (d == WPN_ECLIPSE_RELIC)
                {
                    s->artifacts.eclipse_relic_free   = false;
                    s->artifacts.eclipse_relic_holder = index;
                }
            }
            else
            {
                // giving the weapon to an enemey
                for (int ei = s->num_players; ei < s->num_players + s->num_enemies; ei++){
                    if (s->entities[ei].alive)
                    {
                        if (s->entities[ei].long_storage_count < MAX_LONG_STORAGE)
                            s->entities[ei].long_storage[s->entities[ei].long_storage_count++] = d;

                        if (d == WPN_SOLAR_CORE)
                        {
                            s->artifacts.solar_core_free   = false;
                            s->artifacts.solar_core_holder = ei;
                        }
                        else if (d == WPN_LUNAR_BLADE)
                        {
                            s->artifacts.lunar_blade_free   = false;
                            s->artifacts.lunar_blade_holder = ei;
                        }
                        else if (d == WPN_ECLIPSE_RELIC)
                        {
                            s->artifacts.eclipse_relic_free   = false;
                            s->artifacts.eclipse_relic_holder = ei;
                        }

                        snprintf(s->log[s->log_head % 32], 128,
                            "[PICKUP] Enemy %d picked up %s — kill them to recover it!", ei,
                            WEAPON_TABLE[(int)d].name);
                        s->log_head++;
                        break;
                    }
                }
            }
            sem_post(&s->state_lock);
        }

        sem_wait(&s->print_lock);
        cout << "\n--- Your Turn (Player " << index << ") ---\n";
        cout << "HP: " << s->entities[index].hp << "/" << s->entities[index].max_hp << "\n";
        cout << "Stamina: " << s->entities[index].stamina << "/" << s->entities[index].max_stamina << "\n";
        cout << "[1] Attack (Strike)  — 20% chance to stun enemy\n";
        cout << "[2] Attack (Exhaust)\n";
        cout << "[3] Use Weapon       — Solar Core has 20% stun chance\n";
        cout << "[4] Ultimate Ability (requires Solar Core + Lunar Blade)\n";
        cout << "[5] Swap In\n";
        cout << "[6] Heal\n";
        cout << "[7] Skip\n";
        if (s->artifacts.eclipse_relic_exists && s->artifacts.eclipse_relic_free)
            cout << "[8] Pick up Eclipse Relic (5 slots, 60 dmg)\n";
        cout << "[Q] Quit\n> ";
        cout.flush();

        char choice[8];
        if (!cin.getline(choice, sizeof(choice)))
        {
            break;
        }

        if (choice[0] == 'Q' || choice[0] == 'q')
        {
            sem_post(&s->print_lock);
            kill(s->arbiter_pid, SIGTERM);
            return nullptr;
        }

        PendingAction pa{};
        pa.entity_id = index;
        pa.ready     = true;

        int act = str_to_int(choice);
        switch(act){
            case 1: pa.type = ACTION_ATTACK_STRIKE;  break;
            case 2: pa.type = ACTION_ATTACK_EXHAUST; break;
            case 3: pa.type = ACTION_USE_WEAPON;     break;
            case 4: pa.type = ACTION_ULTIMATE;       break;
            case 5: pa.type = ACTION_SWAP_IN;        break;
            case 6: pa.type = ACTION_HEAL;           break;
            case 7: pa.type = ACTION_SKIP;           break;
            case 8: pa.type = ACTION_PICKUP_ECLIPSE; break;
            default: cout << "Invalid input, defaulting to skip\n"; 
                    pa.type = ACTION_SKIP; 
                    break;
        }

        if (pa.type == ACTION_USE_WEAPON)
        {
            cout << "FOLLOWING WEAPONS ARE PRESENT\n";
            bool wpn_found = false;
            for (int i = 0; i < INVENTORY_SIZE; i++){
                if (s->entities[index].inventory[i] == WPN_NONE)
                {
                    continue;
                }
                WeaponID id = s->entities[index].inventory[i];
                cout << "  [" << (int)id << "] " << WEAPON_TABLE[id].name
                     << "  DMG:" << WEAPON_TABLE[id].damage << "\n";
                wpn_found = true;
                i += WEAPON_TABLE[id].slot_size - 1;
            }
            if (!wpn_found)
            {
                cout << "NO WEAPONS IN THE INVENTORY, forcing skip\n";
                pa.type = ACTION_SKIP;
            }
            else
            {
                cout << "Enter weapon ID: "; 
                cout.flush();
                char wbuf[8]; cin.getline(wbuf, sizeof(wbuf));
                int wid = str_to_int(wbuf);
                if (wid > 0 && wid < 10)
                {
                    pa.weapon_used = (WeaponID)wid;
                }
                else
                {
                    pa.weapon_used = WPN_NONE;
                }
            }
        }

        if (pa.type == ACTION_ULTIMATE)
        {
            bool has_solar = false, has_lunar = false;
            for (int i = 0; i < INVENTORY_SIZE; i++){
                if (s->entities[index].inventory[i] == WPN_SOLAR_CORE)
                {
                    has_solar = true;
                }
                if (s->entities[index].inventory[i] == WPN_LUNAR_BLADE)
                {
                    has_lunar = true;
                }
            }
            if (!has_solar && !has_lunar)
            {
                cout << "ULTIMATE FAILED: Need both Solar Core and Lunar Blade.\n";
                pa.type = ACTION_SKIP;
            }
            else if (!has_solar)
            {
                cout << "ULTIMATE: Have Lunar Blade but need Solar Core.\n";

                for (int i = 0; i < s->entities[index].long_storage_count; i++)
                    if (s->entities[index].long_storage[i] == WPN_SOLAR_CORE)
                        { cout << "Tip: Solar Core is in your long storage — Swap In first.\n"; break; }

            }
            else if (!has_lunar)
            {
                cout << "ULTIMATE: Have Solar Core but need Lunar Blade.\n";
                for (int i = 0; i < s->entities[index].long_storage_count; i++)
                    if (s->entities[index].long_storage[i] == WPN_LUNAR_BLADE)
                        { cout << "Tip: Lunar Blade is in your long storage — Swap In first.\n"; break; }

            }
            else
            {
                cout << "[ULTIMATE] Both artifacts detected! Triggering...\n";
            }
        }

        if (pa.type == ACTION_ATTACK_STRIKE || pa.type == ACTION_ATTACK_EXHAUST || pa.type == ACTION_USE_WEAPON)
        {
            cout << "\nEnemies:\n";
            for (int i = s->num_players; i < s->num_players + s->num_enemies; i++)
                if (s->entities[i].alive)
                    cout << "  [" << i << "] HP:" << s->entities[i].hp
                         << " Stamina:" << s->entities[i].stamina << "\n";
            cout << "Target enemy index: "; cout.flush();
            char tbuf[8]; cin.getline(tbuf, sizeof(tbuf));
            pa.target_id = str_to_int(tbuf);
            int ti = pa.target_id;
            if (ti < s->num_players || ti >= s->num_players + s->num_enemies || !s->entities[ti].alive)
            {
                cout << "Invalid target, selecting first alive enemy\n";
                for (int i = s->num_players; i < s->num_players + s->num_enemies; i++)
                    if (s->entities[i].alive)
                    {
                        pa.target_id = i;
                        break;
                    }
            }
        }

        if (pa.type == ACTION_SWAP_IN)
        {
            Entity& me = s->entities[index];
            cout << "\nCurrent Inventory:\n";
            bool inv_empty = true;
            for (int i = 0; i < INVENTORY_SIZE; i++){
                if (me.inventory[i] == WPN_NONE)
                {
                    continue;
                }
                WeaponID id = me.inventory[i];
                cout << "  [" << (int)id << "] " << WEAPON_TABLE[id].name
                     << "  DMG:" << WEAPON_TABLE[id].damage
                     << "  Slots:" << WEAPON_TABLE[id].slot_size << "\n";
                inv_empty = false;
                i += WEAPON_TABLE[id].slot_size - 1;
            }
            if (inv_empty)
            {
                cout << "  (empty)\n";
            }
            cout << "\nLong Storage:\n";
            if (me.long_storage_count == 0)
            {
                cout << "  (empty) — forcing skip\n";
                pa.type = ACTION_SKIP;
            }
            else
            {
                for (int i = 0; i < me.long_storage_count; i++){
                    WeaponID id = me.long_storage[i];
                    cout << "  [" << (int)id << "] " << WEAPON_TABLE[id].name
                         << "  DMG:" << WEAPON_TABLE[id].damage
                         << "  Slots:" << WEAPON_TABLE[id].slot_size << "\n";
                }
                cout << "Enter weapon ID to swap in: "; 
                cout.flush();
                char wbuf[8]; 
                cin.getline(wbuf, sizeof(wbuf));
                int wid = str_to_int(wbuf);
                bool valid = false;
                
                for (int i = 0; i < me.long_storage_count; i++)
                    if ((int)me.long_storage[i] == wid)
                    {
                        valid = true;
                        break;
                    }
                
                if (!valid)
                {
                    cout << "Invalid selection, forcing skip\n";
                    pa.type = ACTION_SKIP;
                }
                else
                {
                    pa.weapon_used = (WeaponID)wid;
                    cout << "Swapping in " << WEAPON_TABLE[wid].name << " — cannot use until next turn\n";
                }
            }
        }

        sem_post(&s->print_lock);

        sem_wait(&s->state_lock);
        s->pending.ready       = pa.ready;
        s->pending.entity_id   = pa.entity_id;
        s->pending.type        = pa.type;
        s->pending.target_id   = pa.target_id;
        s->pending.weapon_used = pa.weapon_used;
        sem_post(&s->state_lock);
        sem_post(&s->action_sem);

        while (s->active_entity == index && s->phase != PHASE_GAME_OVER)
            usleep(10000);

    }
    pthread_exit(NULL);
}

// sets player start values
void initialize_entities(){
    int num_players = s->num_players;
    for (int i = 0; i < num_players; i++){
        s->entities[i].alive              = true;
        s->entities[i].damage             = s->damage_player;
        s->entities[i].id                 = i;
        s->entities[i].is_player          = true;
        s->entities[i].max_hp             = s->hp_player;
        s->entities[i].hp                 = s->hp_player;
        s->entities[i].speed              = s->speed_player;
        s->entities[i].max_stamina        = s->player_max_stamina;
        s->entities[i].stamina            = 0;
        s->entities[i].pid                = s->hip_pid;
        s->entities[i].inQ                = false;
        s->entities[i].isStunned          = false;
        s->entities[i].waiting_for        = WPN_NONE;
        s->entities[i].long_storage_count = 0;
        for (int j = 0; j < INVENTORY_SIZE; j++)  s->entities[i].inventory[j]    = WPN_NONE;
        for (int j = 0; j < MAX_LONG_STORAGE; j++) s->entities[i].long_storage[j] = WPN_NONE;
    }

    pthread_t threads[MAX_PLAYERS];
    player_thread_arg args[num_players];
    for (int i = 0; i < num_players; i++){
        args[i] = {i, s};
        pthread_create(&threads[i], nullptr, player_thread, &args[i]);
    }

    sem_wait(&s->state_lock);
    s->processes_ready++;
    sem_post(&s->state_lock);

    for (int i = 0; i < num_players; i++) pthread_join(threads[i], NULL);
}

// starts hip process work
int main(){
    signal(SIGTERM, handle_sigterm);
    signal(SIGUSR1, handle_sigusr1);
    connect_to_shared_mem();

    sem_wait(&s->state_lock);
    s->hip_pid = getpid();
    sem_post(&s->state_lock);

    while (s->phase != PHASE_RUNNING)
    {
        usleep(10000);
    }
    initialize_entities();
    munmap(s, sizeof(SharedState));
    return 0;
}
