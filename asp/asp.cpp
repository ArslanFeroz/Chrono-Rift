// enemy ai process code
#include <iostream>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <pthread.h>
#include <csignal>
#include <algorithm>
#include <climits>
#include <ctime>
#include <sys/syscall.h>
#include "../shared/shared_state.h"

using namespace std;

SharedState* s = nullptr;

// data given to npc thread
struct npc_thread_arg
{
    int id;
    SharedState* s;
};

// pauses npc on stun
void handle_sigusr1(int)
{
    sleep(STUN_DURATION);
}

// cleans asp on close
void handle_sigterm(int sig)
{
    (void)sig;
    if (s)
    {
        munmap(s, sizeof(SharedState));
    }
    exit(0);
}

// connects asp with shared memory
void connect_to_shared_mem(){
    int fd = shm_open(SHM_NAME, O_RDWR, 0666);
    if (fd == -1)
    {
        perror("shm_open failed in ASP");
        exit(1);
    }
    s = (SharedState*) mmap(NULL, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
}

// runs one enemy ai thread
void* npc_thread(void* args){
    npc_thread_arg* arg = (npc_thread_arg*) args;
    int index = arg->id;
    SharedState* s = arg->s;

    s->entities[index].tid = (pid_t)syscall(SYS_gettid);
    sem_wait(&s->print_lock);
    cout << "Enemy at index: " << index << " initialized successfully\n";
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
        sem_wait(&s->print_lock);
        cout << "ENEMY AT INDEX: " << index << " got the turn\n";
        sem_post(&s->print_lock);

        PendingAction pa{};
        pa.entity_id = index;
        pa.ready     = true;

        if (rand() % 100 < 15)
        {
            pa.type = ACTION_SKIP;
        }
        else
        {

            int alive_players[MAX_PLAYERS];
            int alive_count = 0;
            int lowest_hp_target = -1;
            int lowest_hp = INT_MAX;
            for (int i = 0; i < s->num_players; i++) {
                if (s->entities[i].alive)
                {
                    alive_players[alive_count++] = i;
                    if (s->entities[i].hp < lowest_hp)
                    {
                        lowest_hp = s->entities[i].hp;
                        lowest_hp_target = i;
                    }
                }
            }
            if (alive_count == 0)
            {
                pa.type = ACTION_SKIP;
            }
            else
            {

                int target = lowest_hp_target;
                if (alive_count > 1 && rand() % 100 < 30)
                {
                    target = alive_players[rand() % alive_count];
                }
                pa.target_id = target;

                int hp_pct = (s->entities[target].hp * 100)
                             / std::max(1, s->entities[target].max_hp);
                int stam   = s->entities[target].stamina;
                int max_st = std::max(1, s->entities[target].max_stamina);

                int action_r = rand() % 100;
                if (hp_pct <= 25)
                {

                    if (action_r < 45)
                    {
                        pa.type = ACTION_ATTACK_STUN;
                    }
                    else
                    {
                        pa.type = ACTION_ATTACK_STRIKE;
                    }
                }
                else if (stam > max_st / 2)
                {

                    if (action_r < 40)
                    {
                        pa.type = ACTION_ATTACK_EXHAUST;
                    }
                    else if (action_r < 60)
                    {
                        pa.type = ACTION_ATTACK_STUN;
                    }
                    else
                    {
                        pa.type = ACTION_ATTACK_STRIKE;
                    }
                }
                else
                {

                    if (action_r < 60)
                    {
                        pa.type = ACTION_ATTACK_STRIKE;
                    }
                    else if (action_r < 85)
                    {
                        pa.type = ACTION_ATTACK_STUN;
                    }
                    else
                    {
                        pa.type = ACTION_ATTACK_EXHAUST;
                    }
                }
            }
        }

        usleep(700000);

        sem_wait(&s->print_lock);
        if (pa.type == ACTION_SKIP)
            cout << "Enemy [" << index << "] chose to skip\n";
        else if (pa.type == ACTION_ATTACK_STUN)
            cout << "Enemy [" << index << "] STUNS player " << pa.target_id
                 << " (HP:" << s->entities[pa.target_id].hp << ")\n";
        else if (pa.type == ACTION_ATTACK_EXHAUST)
            cout << "Enemy [" << index << "] EXHAUSTS player " << pa.target_id
                 << " (STM:" << s->entities[pa.target_id].stamina << ")\n";
        else
            cout << "Enemy [" << index << "] ATTACKS player " << pa.target_id
                 << " (HP:" << s->entities[pa.target_id].hp << ")\n";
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
        {
            usleep(10000);
        }
    }
    pthread_exit(NULL);
}

// sets enemy start values
void initialize_entities(){
    int num_enemies = s->num_enemies;
    int num_players = s->num_players;
    int offset      = num_players;

    sem_wait(&s->print_lock);
    cout << "Total number of enemies: " << num_enemies << "\n";
    sem_post(&s->print_lock);
    for (int i = 0; i < num_enemies; i++){
        int idx = offset + i;
        s->entities[idx].alive              = true;
        s->entities[idx].damage             = s->damage_enemy;
        s->entities[idx].id                 = idx;
        s->entities[idx].is_player          = false;
        s->entities[idx].max_hp             = s->hp_enemy;
        s->entities[idx].hp                 = s->hp_enemy;
        s->entities[idx].speed              = s->speed_enemy;
        s->entities[idx].max_stamina        = s->enemy_max_stamina;
        s->entities[idx].stamina            = 0;
        s->entities[idx].pid                = s->asp_pid;
        s->entities[idx].inQ                = false;
        s->entities[idx].isStunned          = false;
        s->entities[idx].waiting_for        = WPN_NONE;
        s->entities[idx].long_storage_count = 0;
        for (int j = 0; j < INVENTORY_SIZE; j++)  s->entities[idx].inventory[j]    = WPN_NONE;
        for (int j = 0; j < MAX_LONG_STORAGE; j++) s->entities[idx].long_storage[j] = WPN_NONE;
    }

    pthread_t threads[MAX_ENEMIES];
    npc_thread_arg args[num_enemies];
    for (int i = 0; i < num_enemies; i++){
        args[i] = {offset + i, s};
        pthread_create(&threads[i], nullptr, npc_thread, &args[i]);
    }

    sem_wait(&s->state_lock);
    s->processes_ready++;
    sem_post(&s->state_lock);

    for (int i = 0; i < num_enemies; i++) pthread_join(threads[i], NULL);
}

// starts asp process work
int main(){
    signal(SIGUSR1, handle_sigusr1);
    signal(SIGTERM, handle_sigterm);
    connect_to_shared_mem();

    sem_wait(&s->state_lock);
    s->asp_pid = getpid();
    sem_post(&s->state_lock);

    srand((unsigned)(time(nullptr) ^ getpid()));

    while (s->phase != PHASE_RUNNING)
    {
        usleep(10000);
    }
    initialize_entities();
    munmap(s, sizeof(SharedState));
    return 0;
}
