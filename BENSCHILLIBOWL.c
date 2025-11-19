// BENSCHILLIBOWL.c
#include "BENSCHILLIBOWL.h"
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <string.h>

/* The menu array and length must be defined somewhere accessible.
   If your project already defines BENSCHILLIBOWLMenu and
   BENSCHILLIBOWLMenuLength (as shown in your earlier snippet),
   these will be used here. */
extern MenuItem BENSCHILLIBOWLMenu[];
extern int BENSCHILLIBOWLMenuLength;

/* helper prototypes */
bool IsEmpty(BENSCHILLIBOWL* bcb);
bool IsFull(BENSCHILLIBOWL* bcb);
void AddOrderToBack(Order **orders, Order *order);

/* Pick a random menu item using the provided menu array */
MenuItem PickRandomMenuItem() {
    if (BENSCHILLIBOWLMenuLength <= 0) {
        return NULL;
    }
    int idx = rand() % BENSCHILLIBOWLMenuLength;
    return BENSCHILLIBOWLMenu[idx];
}

/* Allocate and initialize the restaurant */
BENSCHILLIBOWL* OpenRestaurant(int max_size, int expected_num_orders) {
    BENSCHILLIBOWL* bcb = malloc(sizeof(BENSCHILLIBOWL));
    if (!bcb) {
        perror("OpenRestaurant: malloc failed");
        return NULL;
    }

    bcb->orders = NULL;
    bcb->current_size = 0;
    bcb->max_size = max_size;
    bcb->next_order_number = 1;
    bcb->orders_handled = 0;
    bcb->expected_num_orders = expected_num_orders;

    if (pthread_mutex_init(&bcb->mutex, NULL) != 0) {
        perror("OpenRestaurant: mutex init failed");
        free(bcb);
        return NULL;
    }
    if (pthread_cond_init(&bcb->can_add_orders, NULL) != 0) {
        perror("OpenRestaurant: cond init failed");
        pthread_mutex_destroy(&bcb->mutex);
        free(bcb);
        return NULL;
    }
    if (pthread_cond_init(&bcb->can_get_orders, NULL) != 0) {
        perror("OpenRestaurant: cond init failed");
        pthread_cond_destroy(&bcb->can_add_orders);
        pthread_mutex_destroy(&bcb->mutex);
        free(bcb);
        return NULL;
    }

    return bcb;
}

/* Close the restaurant: check counts, destroy sync objects, free memory */
void CloseRestaurant(BENSCHILLIBOWL* bcb) {
    if (!bcb) return;

    // Wait until all orders handled (best-effort)
    pthread_mutex_lock(&bcb->mutex);
    if (bcb->orders_handled != bcb->expected_num_orders) {
        fprintf(stderr, "Warning: orders_handled (%d) != expected (%d)\n",
                bcb->orders_handled, bcb->expected_num_orders);
    }
    // Free any remaining orders in queue (should be none)
    Order *cur = bcb->orders;
    while (cur) {
        Order *tmp = cur->next;
        free(cur);
        cur = tmp;
    }
    pthread_mutex_unlock(&bcb->mutex);

    pthread_cond_destroy(&bcb->can_add_orders);
    pthread_cond_destroy(&bcb->can_get_orders);
    pthread_mutex_destroy(&bcb->mutex);

    free(bcb);
}

/* Add an order to the back of the queue (blocks if full). 
   Returns the order number assigned to this order (>=1). */
int AddOrder(BENSCHILLIBOWL* bcb, Order* order) {
    if (!bcb || !order) return -1;

    pthread_mutex_lock(&bcb->mutex);

    // Wait until there is space
    while (bcb->current_size == bcb->max_size) {
        pthread_cond_wait(&bcb->can_add_orders, &bcb->mutex);
    }

    // assign order number
    order->order_number = bcb->next_order_number++;
    order->next = NULL;

    // add to back
    AddOrderToBack(&bcb->orders, order);
    bcb->current_size++;

    // signal cooks that an order is available
    pthread_cond_signal(&bcb->can_get_orders);

    int assigned = order->order_number;
    pthread_mutex_unlock(&bcb->mutex);
    return assigned;
}

/* Remove an order from the front of the queue.
   If no orders left and all expected orders fulfilled, return NULL.
   Otherwise block until an order is available. */
Order *GetOrder(BENSCHILLIBOWL* bcb) {
    if (!bcb) return NULL;

    pthread_mutex_lock(&bcb->mutex);

    // Wait while empty AND there are still expected orders not handled
    while (bcb->current_size == 0) {
        if (bcb->orders_handled >= bcb->expected_num_orders) {
            // No more orders will be produced; signal others and return NULL
            pthread_cond_broadcast(&bcb->can_get_orders);
            pthread_mutex_unlock(&bcb->mutex);
            return NULL;
        }
        pthread_cond_wait(&bcb->can_get_orders, &bcb->mutex);
    }

    // Pop from front
    Order *order = bcb->orders;
    if (order) {
        bcb->orders = order->next;
        order->next = NULL;
        bcb->current_size--;
        // notify customers that there is space
        pthread_cond_signal(&bcb->can_add_orders);
    }

    pthread_mutex_unlock(&bcb->mutex);
    return order;
}

/* Helper: queue empty? */
bool IsEmpty(BENSCHILLIBOWL* bcb) {
    if (!bcb) return true;
    return bcb->current_size == 0;
}

/* Helper: queue full? */
bool IsFull(BENSCHILLIBOWL* bcb) {
    if (!bcb) return false;
    return bcb->current_size >= bcb->max_size;
}

/* Helper: add order to end of single-linked list whose head is *orders */
void AddOrderToBack(Order **orders, Order *order) {
    if (!order) return;
    order->next = NULL;

    if (*orders == NULL) {
        *orders = order;
    } else {
        Order *cur = *orders;
        while (cur->next != NULL) cur = cur->next;
        cur->next = order;
    }
}
