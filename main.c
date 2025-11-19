// main.c
#include "BENSCHILLIBOWL.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

/* Feel free to tweak these values for testing */
#define BENSCHILLIBOWL_SIZE 100
#define NUM_CUSTOMERS 90
#define NUM_COOKS 10
#define ORDERS_PER_CUSTOMER 3
#define EXPECTED_NUM_ORDERS (NUM_CUSTOMERS * ORDERS_PER_CUSTOMER)

/* Global restaurant instance (per assignment instructions) */
BENSCHILLIBOWL *bcb = NULL;

/* Customer thread:
   - each customer places ORDERS_PER_CUSTOMER orders
   - allocate Order, pick item, set customer id and add to restaurant
*/
void* BENSCHILLIBOWLCustomer(void* tid) {
    int customer_id = (int)(long) tid;

    for (int i = 0; i < ORDERS_PER_CUSTOMER; ++i) {
        // allocate order
        Order *ord = malloc(sizeof(Order));
        if (!ord) {
            fprintf(stderr, "Customer %d: malloc failed\n", customer_id);
            continue;
        }
        ord->menu_item = PickRandomMenuItem();
        ord->customer_id = customer_id;
        ord->next = NULL;

        int order_num = AddOrder(bcb, ord);
        if (order_num < 0) {
            // failed to add; free and continue
            free(ord);
        } else {
            printf("Customer %d placed order #%d (%s)\n", customer_id, order_num, ord->menu_item);
        }

        // small random pause to simulate real arrivals
        usleep((rand() % 100) * 1000); // 0-100ms
    }

    return NULL;
}

/* Cook thread:
   - repeatedly GetOrder until NULL returned
   - simulate fulfilling (sleep), then free order and update orders_handled
*/
void* BENSCHILLIBOWLCook(void* tid) {
    int cook_id = (int)(long) tid;
    int orders_fulfilled = 0;

    while (1) {
        Order *ord = GetOrder(bcb);
        if (ord == NULL) break; // no more orders will be produced

        // simulate time to prepare
        usleep((rand() % 200 + 50) * 1000); // 50-250ms

        printf("Cook %d fulfilled order #%d from customer %d (%s)\n",
               cook_id, ord->order_number, ord->customer_id,
               ord->menu_item ? ord->menu_item : "UNKNOWN");

        // increment orders_handled under lock and free order
        pthread_mutex_lock(&bcb->mutex);
        bcb->orders_handled++;
        // If we've reached expected number, wake all waiting cooks
        if (bcb->orders_handled >= bcb->expected_num_orders) {
            pthread_cond_broadcast(&bcb->can_get_orders);
            pthread_cond_broadcast(&bcb->can_add_orders);
        }
        pthread_mutex_unlock(&bcb->mutex);

        free(ord);
        orders_fulfilled++;
    }

    printf("Cook #%d fulfilled %d orders\n", cook_id, orders_fulfilled);
    return NULL;
}

int main() {
    srand((unsigned)time(NULL));

    bcb = OpenRestaurant(BENSCHILLIBOWL_SIZE, EXPECTED_NUM_ORDERS);
    if (!bcb) {
        fprintf(stderr, "Failed to open restaurant\n");
        return 1;
    }

    pthread_t customers[NUM_CUSTOMERS];
    pthread_t cooks[NUM_COOKS];

    // spawn cooks first (they will wait for orders)
    for (long i = 0; i < NUM_COOKS; ++i) {
        if (pthread_create(&cooks[i], NULL, BENSCHILLIBOWLCook, (void*)i) != 0) {
            perror("pthread_create cook");
            return 1;
        }
    }

    // spawn customers
    for (long i = 0; i < NUM_CUSTOMERS; ++i) {
        if (pthread_create(&customers[i], NULL, BENSCHILLIBOWLCustomer, (void*)i) != 0) {
            perror("pthread_create customer");
            return 1;
        }
    }

    // join customers
    for (int i = 0; i < NUM_CUSTOMERS; ++i) {
        pthread_join(customers[i], NULL);
    }

    // After all customers are done, signal cooks in case they are waiting and no orders remain.
    pthread_mutex_lock(&bcb->mutex);
    pthread_cond_broadcast(&bcb->can_get_orders);
    pthread_mutex_unlock(&bcb->mutex);

    // join cooks
    for (int i = 0; i < NUM_COOKS; ++i) {
        pthread_join(cooks[i], NULL);
    }

    // Final close (check counts and free)
    CloseRestaurant(bcb);
    bcb = NULL;

    return 0;
}
 