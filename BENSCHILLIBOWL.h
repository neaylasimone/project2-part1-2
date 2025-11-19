// BENSCHILLIBOWL.h

#ifndef BENSCHILLIBOWL_H
#define BENSCHILLIBOWL_H

#include <pthread.h>
#include <stdbool.h>

/* ----- MENU ITEM TYPE ----- */
typedef const char* MenuItem;

/* ----- ORDER STRUCT ----- */
typedef struct Order {
    int order_number;
    int customer_id;
    MenuItem menu_item;
    struct Order* next;
} Order;

/* ----- RESTAURANT STATE ----- */
typedef struct BENSCHILLIBOWL {
    Order* orders;             // Linked-list queue (head)
    int current_size;          // How many orders are currently in queue
    int max_size;              // Max capacity of queue
    int next_order_number;     // Incrementing ID assigned to each new order
    int orders_handled;        // Number of orders completed by cooks
    int expected_num_orders;   // Total number customers will produce

    pthread_mutex_t mutex;     
    pthread_cond_t can_add_orders;  // Queue not full
    pthread_cond_t can_get_orders;  // Queue not empty
} BENSCHILLIBOWL;

/* ----- API FUNCTIONS (used by main and cooks/customers) ----- */
MenuItem PickRandomMenuItem();

BENSCHILLIBOWL* OpenRestaurant(int max_size, int expected_num_orders);

void CloseRestaurant(BENSCHILLIBOWL* bcb);

int AddOrder(BENSCHILLIBOWL* bcb, Order* order);

Order* GetOrder(BENSCHILLIBOWL* bcb);

/* ----- INTERNAL HELPERS (implemented but normally not called externally) ----- */
bool IsEmpty(BENSCHILLIBOWL* bcb);
bool IsFull(BENSCHILLIBOWL* bcb);
void AddOrderToBack(Order** orders, Order* order);

/* ----- MENU DEFINITION (extern so it is defined elsewhere) ----- */
extern MenuItem BENSCHILLIBOWLMenu[];
extern int BENSCHILLIBOWLMenuLength;

#endif
