# Chrono Rift ⏳⚔️

An advanced, tactical multi-process combat game built from scratch using **C++** and **SFML**. Rather than using a standard single-process setup, **Chrono Rift** is engineered to function like a mini-operating system—utilizing process isolation, low-level inter-process communication (IPC), custom thread scheduling, POSIX synchronization, signal handling, and dynamic memory-style allocation.

---

## 🏗️ System Architecture

The game is divided into three completely isolated processes running in separate address spaces, ensuring true process isolation:

1. **The Arbiter (Central Kernel):** Acts as the central authority. It manages the global game state, coordinates turns, maps memory segments, and strictly serializes all actions to guarantee state integrity.
2. **Human Interfacing Process (HIP):** Captures real-time user keystrokes, handles mouse interactions, and manages the visual game canvas using **SFML**.
3. **Automated Strategic Process (ASP):** The decision-making brain for non-player characters (NPCs) and automated enemy AI.

---

## 🚀 Core Operating Systems Concepts Implemented

### 1. Inter-Process Communication (IPC) & Synchronization
* **POSIX Shared Memory:** The three detached processes share data *exclusively* via allocated shared memory segments (`shm_open`, `mmap`). No high-level abstractions or standard network sockets are utilized.
* **Unnamed Semaphores:** Race conditions and data corruption are mitigated by protecting critical regions in the shared state using POSIX unnamed semaphores (`sem_init`, `sem_wait`, `sem_post`).

### 2. Multithreading & High-Concurrency Mechanics
* **Entity Threads:** Each active hero and enemy entity spawns as an independent thread within its respective process (`std::thread`), managing its local clock and task states concurrently.
* **Stamina-Based Scheduler:** Implements a custom, non-preemptive scheduler that queues and dispatches execution turns to entity threads based on dynamic, real-time stamina consumption rates.

### 3. Asynchronous Signal Handling
* Custom Linux signals are registered and captured to dictate mechanics asynchronously across process boundaries:
  * `SIGUSR1`: Triggered to instantaneously process game mechanics like player stuns or debuffs.
  * `SIGSTOP` / `SIGCONT`: Dispatched by the Arbiter to dynamically freeze and resume entity execution loops during screen transitions or absolute ultimate abilities.

### 4. Resource Allocation & Deadlock Resolution
* **Artifact Contention:** Magical artifacts function as restricted global resources requested by multiple threads.
* **Deadlock Monitor:** A background monitor thread actively tracks resource allocation matrices. If a circular wait condition is detected, it executes an OS-style resolution protocol—breaking the hold-and-wait condition by forcing a state-lock rollback.

### 5. Memory-Style Inventory Management
* The inventory system mimics a raw physical RAM block. Items are assigned contiguous slots, introducing **external fragmentation** as items are discarded. The engine incorporates a custom **memory compaction algorithm** that dynamically shifts allocations to recover contiguous space.

---

## 🛠️ Tech Stack & Tools

* **Language:** C++ (Modern OOP paradigms)
* **Graphics Library:** SFML (Simple and Fast Multimedia Library)
* **API Standards:** POSIX Compliance (Linux API)
* **Containerization & Build:** Docker, GNU Make

---

## 📦 Installation & Setup

### Prerequisites
Ensure you have a Linux environment (or WSL/Docker) with `g++`, `Make`, and `SFML` packages installed.

```bash
# On Ubuntu/Debian based systems:
sudo apt-get update
sudo apt-get install build-essential libsfml-dev


# Clone the repository
git clone [https://github.com/ArslanFeroz/Chrono-Rift.git](https://github.com/ArslanFeroz/Chrono-Rift.git)
cd Chrono-Rift

# Compile all processes using the Makefile
make

./chrono_rift_launcher
