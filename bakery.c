//LLM Generated Code Begins 
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>

/* --- Environment and Timing Constraints --- */
#define MAX_CUSTOMERS_IN_BAKERY 25
#define NUM_CHEFS 4
#define SOFA_CAPACITY 4
#define CUSTOMER_ACTION_TIME 1
#define CHEF_ACTION_TIME 2

/* --- Data Structures --- */
// Represents a single customer and their state
typedef struct CustomerInfo {
    int id;
    int arrival_time;
    pthread_cond_t cake_ready_cond;   // Signaled when the cake is baked
    pthread_cond_t payment_done_cond; // Signaled when payment is fully processed
} CustomerInfo;

// --- Queues and Global State Variables ---
CustomerInfo* service_queue[MAX_CUSTOMERS_IN_BAKERY]; // Queue for customers waiting for a cake
int s_head = 0, s_tail = 0, s_count = 0;
CustomerInfo* payment_queue[MAX_CUSTOMERS_IN_BAKERY]; // Queue for customers ready to pay
int p_head = 0, p_tail = 0, p_count = 0;

int customers_in_bakery = 0, customers_on_sofa = 0, customers_standing = 0;
int is_register_busy = 0;      // Flag to ensure only one payment transaction occurs at a time
volatile int simulation_time = 0;  // Global clock for the simulation
volatile int simulation_end = 0;   // Flag to signal all threads to terminate

// --- Synchronization Primitives ---
pthread_mutex_t bakery_mutex;               // Global mutex to protect all shared data
pthread_cond_t bakery_not_full_cond;     // For customers waiting to enter the bakery
pthread_cond_t sofa_has_space_cond;      // For customers waiting for a seat on the sofa
pthread_cond_t work_available_cond;      // For chefs waiting for any kind of work (bake or pay)
pthread_cond_t register_free_cond;       // For chefs waiting for the cash register to be free

/* --- Function Prototypes --- */
void *chef_thread(void *arg);
void *timer_thread(void *arg);
void *customer_thread(void *arg);

/* --- Main Function --- */
int main() {
    // Initialize all mutexes and condition variables
    pthread_mutex_init(&bakery_mutex, NULL);
    pthread_cond_init(&bakery_not_full_cond, NULL);
    pthread_cond_init(&sofa_has_space_cond, NULL);
    pthread_cond_init(&work_available_cond, NULL);
    pthread_cond_init(&register_free_cond, NULL);

    // Create the pool of chef threads
    pthread_t chef_threads[NUM_CHEFS];
    int chef_ids[NUM_CHEFS];
    for (int i = 0; i < NUM_CHEFS; i++) {
        chef_ids[i] = i + 1;
        pthread_create(&chef_threads[i], NULL, chef_thread, &chef_ids[i]);
    }

    // Read all customer arrival data from standard input before starting the simulation
    pthread_t customer_threads[MAX_CUSTOMERS_IN_BAKERY];
    CustomerInfo customers[MAX_CUSTOMERS_IN_BAKERY];
    int customer_count = 0;
    int time, id;
    char line[100];

    while (fgets(line, sizeof(line), stdin) && strncmp(line, "<EOF>", 5) != 0) {
        if (sscanf(line, "%d Customer %d", &time, &id) == 2 && customer_count < MAX_CUSTOMERS_IN_BAKERY) {
            customers[customer_count] = (CustomerInfo){ .id = id, .arrival_time = time };
            pthread_cond_init(&customers[customer_count].cake_ready_cond, NULL);
            pthread_cond_init(&customers[customer_count].payment_done_cond, NULL);
            customer_count++;
        }
    }
    
    // *** MODIFICATION FOR INSTANT START ***
    // Set the simulation's start time to the arrival time of the first customer.
    // This removes any real-world delay at the beginning of the program.
    if (customer_count > 0) {
        simulation_time = customers[0].arrival_time;
    }

    // Start the global timer thread
    pthread_t timer;
    pthread_create(&timer, NULL, timer_thread, NULL);

    // Create customer threads at their specified arrival times
    for (int i = 0; i < customer_count; i++) {
        while (simulation_time < customers[i].arrival_time) {
            usleep(10000); // Wait for the global clock to reach the customer's arrival time
        }
        pthread_create(&customer_threads[i], NULL, customer_thread, &customers[i]);
    }

    // --- Cleanup Phase ---
    // Wait for all customer threads to complete their lifecycle
    for (int i = 0; i < customer_count; i++) {
        pthread_join(customer_threads[i], NULL);
    }

    // Signal the end of the simulation and wait for chef threads to exit
    simulation_end = 1;
    pthread_cond_broadcast(&work_available_cond); // Wake up any sleeping chefs
    for (int i = 0; i < NUM_CHEFS; i++) {
        pthread_join(chef_threads[i], NULL);
    }
    
    // Stop the timer thread
    pthread_cancel(timer);
    pthread_join(timer, NULL);
    
    // Destroy all mutexes and condition variables to free resources
    for (int i = 0; i < customer_count; i++) {
        pthread_cond_destroy(&customers[i].cake_ready_cond);
        pthread_cond_destroy(&customers[i].payment_done_cond);
    }
    pthread_mutex_destroy(&bakery_mutex);
    pthread_cond_destroy(&bakery_not_full_cond);
    pthread_cond_destroy(&sofa_has_space_cond);
    pthread_cond_destroy(&work_available_cond);
    pthread_cond_destroy(&register_free_cond);

    return 0;
}

/**
 * @brief Manages the global simulation clock.
 * This thread increments the `simulation_time` variable by 1 every second.
 */
void *timer_thread(void *arg) {
    while(!simulation_end) {
        sleep(1);
        simulation_time++;
    }
    return NULL;
}

/**
 * @brief Simulates the entire lifecycle of a single customer.
 * Each customer performs a sequence of actions: enter, sit, request cake, pay, and leave.
 * Each action is logged and takes 1 second of simulation time.
 */
void *customer_thread(void *arg) {
    CustomerInfo *info = (CustomerInfo *)arg;
    
    // 1. Enter Bakery
    pthread_mutex_lock(&bakery_mutex);
    while (customers_in_bakery >= MAX_CUSTOMERS_IN_BAKERY) {
        pthread_cond_wait(&bakery_not_full_cond, &bakery_mutex);
    }
    customers_in_bakery++;
    printf("%d Customer %d enters\n", simulation_time, info->id);
    pthread_mutex_unlock(&bakery_mutex);
    sleep(CUSTOMER_ACTION_TIME);

    // 2. Sit on Sofa (or stand and wait for a spot)
    pthread_mutex_lock(&bakery_mutex);
    if (customers_on_sofa < SOFA_CAPACITY) {
        customers_on_sofa++;
        printf("%d Customer %d sits\n", simulation_time, info->id);
    } else {
        customers_standing++;
        pthread_cond_wait(&sofa_has_space_cond, &bakery_mutex);
        customers_standing--;
        customers_on_sofa++;
        printf("%d Customer %d sits\n", simulation_time, info->id);
    }
    pthread_mutex_unlock(&bakery_mutex);
    sleep(CUSTOMER_ACTION_TIME);

    // 3. Request Cake
    printf("%d Customer %d requests cake\n", simulation_time, info->id);
    sleep(CUSTOMER_ACTION_TIME); // Perform the 1-second "request" action

    // After the action, add the request to the queue and wait for the cake
    pthread_mutex_lock(&bakery_mutex);
    service_queue[s_tail] = info;
    s_tail = (s_tail + 1) % MAX_CUSTOMERS_IN_BAKERY;
    s_count++;
    pthread_cond_signal(&work_available_cond);
    pthread_cond_wait(&info->cake_ready_cond, &bakery_mutex);
    
    // 4. Pay for the Cake
    printf("%d Customer %d pays\n", simulation_time, info->id);
    pthread_mutex_unlock(&bakery_mutex);
    sleep(CUSTOMER_ACTION_TIME); // Perform the 1-second "pays" action
    
    // After paying, get in the payment queue and wait for a chef
    pthread_mutex_lock(&bakery_mutex);
    payment_queue[p_tail] = info;
    p_tail = (p_tail + 1) % MAX_CUSTOMERS_IN_BAKERY;
    p_count++;
    pthread_cond_signal(&work_available_cond);
    pthread_cond_wait(&info->payment_done_cond, &bakery_mutex);
    
    // 5. Leave the Bakery
    printf("%d Customer %d leaves\n", simulation_time, info->id);
    customers_in_bakery--;
    customers_on_sofa--;
    pthread_cond_broadcast(&bakery_not_full_cond);
    if (customers_standing > 0) {
        pthread_cond_signal(&sofa_has_space_cond);
    }
    pthread_mutex_unlock(&bakery_mutex);

    return NULL;
}

/**
 * @brief Simulates a single chef's work loop.
 * Chefs are part of a worker pool. They prioritize accepting payments over baking cakes.
 * A chef will wait if there is no work or if the only available work cannot be started
 * (e.g., payment is needed but the register is busy).
 */
void *chef_thread(void *arg) {
    int chef_id = *(int *)arg;
    while (!simulation_end) {
        pthread_mutex_lock(&bakery_mutex);

        // Wait for any work to become available. A chef waits if:
        // - There are no cakes to bake AND
        // - (There's no one in the payment line OR the register is busy)
        while (s_count == 0 && (p_count == 0 || is_register_busy) && !simulation_end) {
            pthread_cond_wait(&work_available_cond, &bakery_mutex);
        }

        if (simulation_end) {
            pthread_mutex_unlock(&bakery_mutex);
            break;
        }

        CustomerInfo* customer_to_serve = NULL;
        int is_payment_task = 0;

        // Priority 1: Accept a payment if the register is free.
        if (p_count > 0 && !is_register_busy) {
            is_payment_task = 1;
            is_register_busy = 1;
            customer_to_serve = payment_queue[p_head];
            p_head = (p_head + 1) % MAX_CUSTOMERS_IN_BAKERY;
            p_count--;
            printf("%d Chef %d accepts payment for Customer %d\n", simulation_time, chef_id, customer_to_serve->id);
        } 
        // Priority 2: Bake a cake if no payment work is possible.
        else if (s_count > 0) {
            is_payment_task = 0;
            customer_to_serve = service_queue[s_head];
            s_head = (s_head + 1) % MAX_CUSTOMERS_IN_BAKERY;
            s_count--;
            printf("%d Chef %d bakes for Customer %d\n", simulation_time, chef_id, customer_to_serve->id);
        } else {
            // This case occurs if the only work is payment but the register is busy.
            // The chef unlocks and loops to wait on the condition again.
            pthread_mutex_unlock(&bakery_mutex);
            continue;
        }

        // Unlock the mutex during the long 2-second action to allow other threads to run.
        pthread_mutex_unlock(&bakery_mutex);
        sleep(CHEF_ACTION_TIME);
        pthread_mutex_lock(&bakery_mutex);

        // Complete the task and signal the appropriate customer or other threads.
        if (is_payment_task) {
            is_register_busy = 0;
            pthread_cond_signal(&customer_to_serve->payment_done_cond); // Signal the customer they can leave
            pthread_cond_broadcast(&work_available_cond); // Wake all chefs to check for new work
        } else {
            pthread_cond_signal(&customer_to_serve->cake_ready_cond); // Signal customer their cake is ready
        }
        
        pthread_mutex_unlock(&bakery_mutex);
    }
    return NULL;
}
//LLM Generated Code Ends