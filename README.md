# Office Bakery Simulation

A multithreaded C (POSIX threads) simulation of customers and chefs in a small office bakery. Customers enter, take a seat on a limited sofa, request a cake, pay at a single cash register and leave. Chefs bake cakes and accept payments. The project focuses on coordinating these threads over shared state with mutexes and condition variables.

This project was developed as part of an Operating Systems course at IIIT Hyderabad (Part C of the course's bakery synchronization assignment, "Fighting for the Resources"). Its purpose is to exercise concurrency, multithreading, synchronization and bounded-resource management.

## Overview

The program reads a list of customer arrival events from standard input, creates one thread per customer at its arrival time, and runs a pool of four chef threads. A separate timer thread advances a shared simulated clock once per second. Every state change is printed with the simulated timestamp at which it happens.

## Motivation and Learning Objectives

The simulation was written to practise:

- Creating and joining POSIX threads with `pthread_create` and `pthread_join`.
- Protecting shared state with a single global mutex.
- Using condition variables to block and wake threads on a predicate rather than polling.
- Modelling bounded resources (bakery capacity, sofa seats, cash register, chefs).
- Reasoning about lost wake-ups, spurious wake-ups and the need for `while`-loop predicates.

## Problem Statement

- The bakery holds at most **25** customers at a time.
- The sofa has **4** seats. A customer who arrives when the sofa is full stands until a seat frees up.
- A customer's lifecycle is: enter → sit → request cake → wait for cake → pay → wait for payment acceptance → leave.
- There are **4** chefs. A chef either bakes a cake for a customer waiting in the service line or accepts a payment at the single cash register.
- Only one payment can be processed at a time.
- Customer actions take 1 simulated second each; chef actions take 2 simulated seconds each.

## Features

- One thread per customer and per chef, plus a timer thread for the simulated clock.
- Capacity limits on the bakery (25) and the sofa (4), with standing customers when the sofa is full.
- A FIFO service queue for cake orders and a FIFO payment queue.
- Payment priority: chefs take a pending payment before starting a new bake when the register is free.
- Timestamped, line-oriented event log on standard output.

## Simulation Architecture and Workflow

### Entities

| Entity | Implementation | Role |
|---|---|---|
| Main thread | `main()` | Reads input, creates customer threads at their arrival times, waits for them, then shuts down chefs and the timer. |
| Customer | `customer_thread()`, one thread per arrival | Performs the customer lifecycle. |
| Chef | `chef_thread()`, four threads | Pulls work from the payment and service queues. |
| Clock | `timer_thread()`, one thread | Increments `simulation_time` every second. |

### Customer lifecycle

```mermaid
flowchart LR
    A[Enter bakery<br/>1 s] --> B[Sit on sofa<br/>or stand<br/>1 s]
    B --> C[Request cake<br/>1 s]
    C --> D[Join service queue<br/>wait for cake<br/>chef: bake 2 s]
    D --> E[Pay<br/>1 s]
    E --> F[Join payment queue<br/>wait for chef<br/>chef: accept 2 s]
    F --> G[Leave bakery]
```

Each customer step is a `sleep(CUSTOMER_ACTION_TIME)` performed outside the mutex, except for the state changes, which happen under `bakery_mutex`.

### Simulation lifecycle

1. `main()` initialises the mutex and condition variables, then starts the four chef threads.
2. `main()` reads lines of the form `<time> Customer <id>` until `<EOF>` or end of input. At most 25 valid lines are kept; others are ignored.
3. `simulation_time` is set to the first customer's arrival time, so the run starts immediately rather than at time 0.
4. The timer thread starts. `main()` busy-waits (in 10 ms `usleep` steps) until the clock reaches each customer's arrival time, then creates that customer's thread.
5. When all customer threads have been joined, `main()` sets `simulation_end`, broadcasts `work_available_cond`, joins the chefs, cancels and joins the timer, and destroys the synchronization objects.

## Concurrency and Multithreading Model

- **Threads:** 4 chefs + N customers (N ≤ 25) + 1 timer + the main thread.
- **Shared state:** the two queues (`service_queue`, `payment_queue`), their head/tail/count variables, the occupancy counters (`customers_in_bakery`, `customers_on_sofa`, `customers_standing`), the register flag (`is_register_busy`), and the two termination/clock globals.
- **Per-customer state:** each `CustomerInfo` owns two condition variables, `cake_ready_cond` and `payment_done_cond`, which a chef signals to release that specific customer.
- **Long actions run outside the lock.** Chefs and customers release `bakery_mutex` before their `sleep()` calls, so other threads can make progress while an action is in progress. The chef holds `is_register_busy` across its 2-second payment, which is how the single register is modelled.

## Synchronization Mechanisms

The implementation uses **POSIX mutexes and condition variables only**. No semaphores are used.

| Primitive | Purpose |
|---|---|
| `bakery_mutex` | Single global mutex guarding all shared queues and counters. |
| `bakery_not_full_cond` | Customers waiting for room in the bakery. |
| `sofa_has_space_cond` | Standing customers waiting for a sofa seat. |
| `work_available_cond` | Chefs waiting for a cake order or payment. |
| `register_free_cond` | Declared and initialised, but **never waited on or signalled**; the register is currently tracked by `is_register_busy` and the chefs' `work_available_cond` wait. |
| `cake_ready_cond` (per customer) | Chef → customer: cake is baked. |
| `payment_done_cond` (per customer) | Chef → customer: payment accepted. |

Condition variables are always waited on in a loop that re-checks the predicate, with two exceptions noted under [Known Limitations](#known-limitations).

## Shared Resource Management

| Resource | Capacity | How it is enforced |
|---|---|---|
| Bakery occupancy | 25 | Customer threads are created only for the first 25 valid input lines. Entry also waits on `bakery_not_full_cond` while `customers_in_bakery >= 25`, which is never true in practice given the input cap. |
| Sofa seats | 4 | `customers_on_sofa` is checked under the mutex; a customer who cannot sit increments `customers_standing` and waits on `sofa_has_space_cond`. A seated customer keeps the seat until they leave. |
| Cash register | 1 | `is_register_busy` is set when a chef takes a payment and cleared after the chef's 2-second action. |
| Chefs (ovens) | 4 | Four chef threads; each performs one job at a time. |

## Scheduling and Waiting Mechanisms

- **Queues:** cake orders and payments are kept in fixed-size circular arrays (`MAX_CUSTOMERS_IN_BAKERY` entries). Both are served in arrival order.
- **Chef priority:** in `chef_thread()`, a pending payment is taken first if the register is free; otherwise a cake order is baked. A chef whose only option is a blocked payment goes back to waiting.
- **Wake-up policy:** after a payment completes, the chef broadcasts `work_available_cond` so that waiting chefs re-evaluate. Otherwise chefs and customers use `pthread_cond_signal`.
- **Clock-based waiting:** the main thread polls the simulated clock with `usleep(10000)` until each arrival time. Customer and chef actions use `sleep()`, so the simulated clock is driven by wall-clock time through the timer thread.

## Event Handling and Timestamp Management

- `simulation_time` is a global `volatile int` incremented once per second by the timer thread. It is read without the mutex when printing and when the main thread checks arrival times.
- Each event is printed with `simulation_time` at the moment of the print call.
- Because actions use real `sleep()` calls and the clock is incremented by a separate thread, timestamps reflect the scheduling of those threads and can vary slightly between runs.

## Race Conditions, Deadlock and Starvation

**Design intent (supported by the code):**

- Shared queues and counters are only touched while `bakery_mutex` is held, so the queue operations and counter updates are not interleaved.
- Each customer waits on its own condition variable, so a chef's signal wakes the intended customer.
- The code acquires only one mutex, so there is no lock-ordering cycle that could cause a deadlock among the locks it uses.
- Chefs and customers wait only when they cannot progress; the timer and `simulation_end` allow chefs to exit when all customers are done.

**What the project does not guarantee:**

- The code is not verified to be free of race conditions. `simulation_time` and `simulation_end` are `volatile int` values accessed without a mutex; `volatile` does not provide the atomicity or memory ordering needed for a formally race-free program in C.
- FIFO order is enforced for the cake and payment queues. Sofa and standing order is **not** enforced: the standing customers are woken with `pthread_cond_signal`, whose wake-up order is unspecified.
- Starvation is not prevented by design. A customer who keeps losing the sofa-seat wake-up could wait longer than others; the chef-priority rule means payments can delay cake orders.

## Input and Output Formats

### Input (standard input)

One event per line:

```
<arrival_time> Customer <id>
...
<EOF>
```

- `arrival_time` and `id` are integers, parsed by `sscanf("%d Customer %d")`.
- Input is read until the line `<EOF>` or end of file. Lines that do not match the format are ignored.
- Only the first 25 valid customer lines are used.
- Lines longer than 99 characters are split by `fgets` and the remainder is then parsed as a separate (usually invalid) line.
- Arrival times are used as given; they are not sorted, and the program does not check monotonicity.

### Output (standard output)

One line per completed event, in the format:

```
<timestamp> Customer <id> enters
<timestamp> Customer <id> sits
<timestamp> Customer <id> requests cake
<timestamp> Chef <id> bakes for Customer <id>
<timestamp> Customer <id> pays
<timestamp> Chef <id> accepts payment for Customer <id>
<timestamp> Customer <id> leaves
```

The program does not print a line when a customer stands because the sofa is full; the standing customer's `sits` line appears when they get a seat.

## Compilation and Execution

Requirements: a POSIX environment with `gcc` and the pthread library.

```bash
gcc -Wall -pthread -o bakery bakery.c
./bakery < input.txt
```

or interactively:

```bash
./bakery
10 Customer 1
11 Customer 2
<EOF>
```

The run takes real time, because each simulated second is a real second.

## Example Execution

No sample input files are included in the repository. The following input was run against the current `bakery.c` (compiled with `gcc -Wall -Wextra -pthread`) and the output was produced by the program; timestamps and the interleaving of chef and customer lines can vary between runs.

Input:

```
1 Customer 1
1 Customer 2
2 Customer 3
2 Customer 4
2 Customer 5
3 Customer 6
<EOF>
```

Output (abridged):

```
1 Customer 1 enters
1 Customer 2 enters
2 Customer 1 sits
2 Customer 2 sits
2 Customer 3 enters
2 Customer 4 enters
2 Customer 5 enters
3 Customer 2 requests cake
3 Customer 1 requests cake
3 Customer 6 enters
3 Customer 3 sits
3 Customer 4 sits
4 Chef 1 bakes for Customer 2
4 Chef 2 bakes for Customer 1
...
7 Chef 1 accepts payment for Customer 2
...
9 Customer 5 sits
...
18 Customer 6 leaves
```

Customer 5 stood until a sofa seat freed at time 9. Customers 1 and 2 were served in arrival order by the service queue; both were baked by different chefs in parallel.

## Repository Structure

```
.
├── bakery.c    # Complete implementation (single source file)
├── README.md   # This document
└── .gitignore
```

## Technologies and Operating System Concepts Demonstrated

- **Language and APIs:** C (C99-style declarations), POSIX threads (`pthread_create`, `pthread_join`, `pthread_cancel`), `pthread_mutex_*`, `pthread_cond_*`, `sleep`/`usleep`.
- **Concepts:** thread lifecycle, mutual exclusion, condition-variable signalling, the producer–consumer pattern (customers produce orders and payments; chefs consume them), bounded buffers implemented as circular queues, resource counting, and a single-holder resource (the cash register).

## Known Limitations

These are based on reading `bakery.c`. Items marked *(latent)* were not triggered in the sample run above but are visible in the code.

1. **Sofa wake-up order is not FIFO.** `sofa_has_space_cond` is signalled with `pthread_cond_signal`, so the standing customer who wakes is not guaranteed to be the longest-waiting one.
2. **Waits without a predicate loop.** The customer's cake and payment waits (`pthread_cond_wait(&info->cake_ready_cond, ...)` and `payment_done_cond`) and the standing customer's wait on `sofa_has_space_cond` are not inside `while` loops. *(latent)* A spurious wake-up would let a customer proceed before the cake is ready, or let a standing customer take a seat when none is free.
3. **Unsynchronised clock.** `simulation_time` and `simulation_end` are `volatile int` read and written across threads without a mutex or atomics, which is a data race in C.
4. **Unused declaration.** `register_free_cond` is initialised and destroyed but never used; the register is modelled by `is_register_busy`.
5. **Busy-wait in main.** Arrival times are awaited by polling every 10 ms rather than by blocking.
6. **Input is read all at once.** Events are not streamed, and a customer's arrival is only processed after the whole input is read.
7. **Silent input handling.** Malformed lines and lines beyond the 25th valid customer are dropped without a message. Arrival times are not validated.
8. **Timing depends on real time.** Actions use `sleep()`, so a run takes real time and the simulated clock can drift relative to the event order under load.
9. **No input validation for duplicate or out-of-order arrivals** beyond the order in which they are read.
10. **Build is not checked for warnings.** Compilation with `-Wall -Wextra` reports an unused parameter in `timer_thread`.

