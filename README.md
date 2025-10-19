Project: Office Bakery — Part C (Fighting for the resources)

This directory contains the C solution for Part C of the bakery synchronization problem ("Fighting for the resources").

How to build and run
- Build (using gcc):

```bash
gcc bakery bakery.c
```

- Run with input (timestamps + Customer lines, terminated by EOF):

```bash
./bakery
10 Customer 1
11 Customer 2
... <EOF>
```

Notes about outputs and timing
- Each printed output line corresponds to a completed action and is timestamped. In this implementation every customer action (entering, sitting, requesting cake, paying, leaving) is treated as taking exactly 1 second. Each chef action (baking a cake or accepting payment) takes exactly 2 seconds. When an action completes the program prints the corresponding line with the current timestamp.

- The program prints one or more lines that may share the same timestamp when multiple actions complete at the same second. Each printed line is produced at the moment the simulated time for that action completes. For example, if two chefs finish baking at the same simulated second, both lines will show the same timestamp.

Assumptions made in the implementation
1) Time model and action atomicity
  - Time is modeled in discrete integer seconds based on the input timestamps and action durations.
  - Customer actions: 1 second each; Chef actions: 2 seconds each.
  - Actions are atomic and cannot be preempted or split. Once a thread (customer or chef) starts an action it holds the required resources until the action's duration elapses.

2) Capacity and seating
  - The bakery capacity is a hard limit of 25 customers. If a customer arrives while the bakery already contains 25 customers (counting seated, standing, and being served), that customer does not enter and is ignored.
  - The sofa has 4 seats. When a customer arrives and the sofa has space, they will immediately sit (taking 1 second for the sitOnSofa action). If the sofa is full, the arriving customer will stand in a FIFO standing queue.
  - Once a customer sits on the sofa their seat is reserved for them until they finish payment and leave; the seat is not given to another customer until the original customer departs.

3) Ordering and fairness
  - Sofa and standing queues are FIFO. When a chef becomes available, they pick the customer who has been on the sofa the longest (head of the sofa queue) to start getcake.
  - Whenever a sofa seat becomes free (because a customer has been taken away to get a cake or has left), if there are standing customers, the longest-waiting standing customer immediately moves to the sofa (this movement is considered an action that takes 1 second).

4) Concurrency limits
  - Up to 4 chefs can bake concurrently and up to 4 customers can be 'getting cake' (the getcake action) concurrently, matching the four ovens.
  - A chef must be executing bakecake concurrently with a customer executing getcake in order for either action to proceed (producer-consumer pairing). The implementation uses semaphores/condition variables to enforce these pairings.

5) Payment and cashier
  - There is only one cash register. Even though any chef can accept a payment, only one chef can perform acceptPayment at a time; chefs must acquire the payment lock before taking payment.
  - A customer must perform the pay action (1 second) and then wait for a chef to acceptPayment (2 seconds). The chef prioritizes accepting payments over starting new baking jobs when they notice a pending payment.
  - The chef that baked the cake is not required to accept the payment — any available chef can accept it — but the implementation uses a global payment queue so the earliest-paying customer is accepted first (FIFO).

6) Non-determinism and allowed variation in outputs
  - The system is concurrent and scheduling-dependent. The implementation enforces FIFO ordering for sofa/standing queues and for payment acceptance, which reduces nondeterminism for those interactions.
  - Remaining nondeterminism arises from thread scheduling when multiple chefs or customers become eligible to act at the same timestamp. This can affect which chef is assigned to a particular customer (when several chefs are idle) and which payment-accepting chef picks up a payment (when several chefs are free and a payment is pending).
  - Expected variation: For the same input, the timestamps and action sequences will be stable for queue-driven events (enter, sit, move from standing to sofa, request cake, pay, leave). Variation is possible in which chef id labels appear in the lines for bake/acceptPayment events when multiple chefs are equally eligible. In other words, the ordering of Chef ids for equivalent events is non-deterministic but timing and logical ordering (e.g., customer pays before payment accepted) are preserved.

7) Handling extra arrivals (after 25 customers)
  - Any customer arrival line from the input that would raise the total number of customers inside the bakery above 25 is dropped — the customer does not enter, and no actions (sit/getcake/pay/leave) are generated for that input line.
  - The program does not queue input lines outside the 25-customer limit; they are simply ignored. This choice follows the problem statement: "A customer will not enter the office bakery if it is filled to capacity with other customers." If you want arrivals to be retried or buffered externally, wrap the program and re-submit the input when capacity frees up.

8) Timestamp handling
  - Input timestamps indicate when the customer attempts to enter. If multiple inputs share the same timestamp, they are processed in the order they appear in the input file.
  - The simulation clock advances according to action durations and the earliest pending event. Output timestamps reflect the simulated time when each action completes (not wall-clock time). The program ensures that printed timestamps are consistent with the durations specified above.

9) Print semantics
  - Each action completion produces a single output line in the format: "<timestamp> <Actor> <id> <action description>".
  - Each printed line corresponds to a simulated second; that is, any action taking 1 second finishes at an integer second and prints at that second. Chef 2-second actions finish at integer seconds as well (the program advances time in whole seconds), so prints for those actions may land on even or odd timestamps depending on start time.

10) Implementation notes and simplifications
  - The code focuses on correct synchronization and preserving the constraints in the problem statement. It assumes reliable input of the form: "<timestamp> Customer <id>" per line, followed by EOF.
  - The program uses POSIX threads and standard synchronization primitives (mutexes, condition variables, semaphores). It requires a POSIX-compatible environment.

