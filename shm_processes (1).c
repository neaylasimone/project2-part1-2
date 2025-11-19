/* shm_processes.c
 * Usage: ./ref_psdd <numParents> <numStudents>
 *   numParents = 1  -> Dear Old Dad only
 *   numParents = 2  -> Dear Old Dad + Lovable Mom
 *   numStudents >=1 -> number of Poor Student processes
 *
 * Semaphores: SysV sem (one semaphore) used as a mutex protecting BankAccount.
 * Shared memory: single int (BankAccount).
 *
 * Clean up: send SIGINT (Ctrl-C) to the controller process to remove shm/sem and kill children.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/types.h>
#include <sys/sem.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <string.h>
#include <errno.h>

#define BANK_INDEX 0

/* global IDs for cleanup */
static int g_shm_id = -1;
static int *g_shm_ptr = NULL;
static int g_sem_id = -1;

/* store children pids to allow targeted kills on cleanup */
static pid_t *g_child_pids = NULL;
static int g_num_children = 0;

union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

/* semaphore helpers */
void sem_wait_custom(int semid) {
    struct sembuf op = {0, -1, 0};
    if (semop(semid, &op, 1) == -1) {
        perror("semop wait");
        /* if semop fails due to signal, just return */
    }
}

void sem_post_custom(int semid) {
    struct sembuf op = {0, +1, 0};
    if (semop(semid, &op, 1) == -1) {
        perror("semop post");
    }
}

/* cleanup function called on SIGINT or termination */
void cleanup_and_exit(int signum) {
    (void)signum;
    printf("\nController: Cleaning up, killing child processes...\n");
    fflush(stdout);

    if (g_num_children > 0 && g_child_pids) {
        for (int i = 0; i < g_num_children; ++i) {
            pid_t p = g_child_pids[i];
            if (p > 0) {
                kill(p, SIGTERM);
            }
        }
    }

    /* wait briefly for children to die */
    usleep(200000);

    /* detach and remove shared memory */
    if (g_shm_ptr != NULL) {
        shmdt((void *)g_shm_ptr);
        g_shm_ptr = NULL;
    }
    if (g_shm_id != -1) {
        shmctl(g_shm_id, IPC_RMID, NULL);
        g_shm_id = -1;
    }

    /* remove sem */
    if (g_sem_id != -1) {
        semctl(g_sem_id, 0, IPC_RMID);
        g_sem_id = -1;
    }

    free(g_child_pids);
    g_child_pids = NULL;
    g_num_children = 0;

    printf("Controller: cleanup complete. Exiting.\n");
    fflush(stdout);
    exit(0);
}

/* Dear Old Dad process */
void dear_old_dad(int *BankAccount, int semid) {
    srand(time(NULL) ^ (getpid()<<16));
    int localBalance;

    while (1) {
        sleep(rand() % 6); // 0-5 seconds

        printf("Dear Old Dad: Attempting to Check Balance\n");
        fflush(stdout);

        sem_wait_custom(semid);
        localBalance = BankAccount[BANK_INDEX];

        int r = rand();
        if (r % 2 == 0) {
            if (localBalance < 100) {
                int amount = rand() % 101; // 0-100
                if (rand() % 2 == 0) {
                    localBalance += amount;
                    BankAccount[BANK_INDEX] = localBalance;
                    printf("Dear Old Dad: Deposits $%d / Balance = $%d\n", amount, localBalance);
                } else {
                    printf("Dear Old Dad: Doesn't have any money to give\n");
                }
            } else {
                printf("Dear Old Dad: Thinks Student has enough Cash ($%d)\n", localBalance);
            }
        } else {
            printf("Dear Old Dad: Last Checking Balance = $%d\n", localBalance);
        }

        fflush(stdout);
        sem_post_custom(semid);
    }
}

/* Lovable Mom process */
void lovable_mom(int *BankAccount, int semid) {
    srand(time(NULL) ^ (getpid()<<8));
    int localBalance;

    while (1) {
        sleep(rand() % 11); // 0-10 seconds

        printf("Loveable Mom: Attempting to Check Balance\n");
        fflush(stdout);

        sem_wait_custom(semid);
        localBalance = BankAccount[BANK_INDEX];

        /* Mom: If last localBalance <= 100, always deposit */
        if (localBalance <= 100) {
            int amount = rand() % 126; // 0-125
            localBalance += amount;
            BankAccount[BANK_INDEX] = localBalance;
            printf("Loveable Mom: Deposits $%d / Balance = $%d\n", amount, localBalance);
        } else {
            printf("Loveable Mom: Last Checking Balance = $%d\n", localBalance);
        }

        fflush(stdout);
        sem_post_custom(semid);
    }
}

/* Poor Student process */
void poor_student(int *BankAccount, int semid) {
    srand(time(NULL) ^ getpid());
    int localBalance;

    while (1) {
        sleep(rand() % 6); // 0-5 seconds

        printf("Poor Student: Attempting to Check Balance\n");
        fflush(stdout);

        sem_wait_custom(semid);
        localBalance = BankAccount[BANK_INDEX];

        int r = rand();
        if (r % 2 == 0) {
            int need = rand() % 51; // 0-50
            printf("Poor Student needs $%d\n", need);
            if (need <= localBalance) {
                localBalance -= need;
                BankAccount[BANK_INDEX] = localBalance;
                printf("Poor Student: Withdraws $%d / Balance = $%d\n", need, localBalance);
            } else {
                printf("Poor Student: Not Enough Cash ($%d)\n", localBalance);
            }
        } else {
            printf("Poor Student: Last Checking Balance = $%d\n", localBalance);
        }

        fflush(stdout);
        sem_post_custom(semid);
    }
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <numParents (1 or 2)> <numStudents>\n", argv[0]);
        exit(1);
    }

    int numParents = atoi(argv[1]);
    int numStudents = atoi(argv[2]);
    if (!(numParents == 1 || numParents == 2) || numStudents < 1) {
        fprintf(stderr, "Invalid args. numParents must be 1 or 2, numStudents >= 1\n");
        exit(1);
    }

    /* Register cleanup handler */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = cleanup_and_exit;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* Create shared memory for one int */
    g_shm_id = shmget(IPC_PRIVATE, sizeof(int), IPC_CREAT | 0666);
    if (g_shm_id < 0) {
        perror("shmget");
        exit(1);
    }

    g_shm_ptr = (int *) shmat(g_shm_id, NULL, 0);
    if (g_shm_ptr == (void *) -1) {
        perror("shmat");
        /* remove shm before exit */
        shmctl(g_shm_id, IPC_RMID, NULL);
        exit(1);
    }

    /* initialize bank account to 0 */
    g_shm_ptr[BANK_INDEX] = 0;

    /* create semaphore (1 semaphore) and init to 1 */
    g_sem_id = semget(IPC_PRIVATE, 1, IPC_CREAT | 0666);
    if (g_sem_id < 0) {
        perror("semget");
        shmdt(g_shm_ptr);
        shmctl(g_shm_id, IPC_RMID, NULL);
        exit(1);
    }
    union semun arg;
    arg.val = 1;
    if (semctl(g_sem_id, 0, SETVAL, arg) == -1) {
        perror("semctl SETVAL");
        shmdt(g_shm_ptr);
        shmctl(g_shm_id, IPC_RMID, NULL);
        semctl(g_sem_id, 0, IPC_RMID);
        exit(1);
    }

    /* prepare to store children pids: numParents + numStudents */
    int totalChildren = numParents + numStudents;
    g_child_pids = calloc(totalChildren, sizeof(pid_t));
    g_num_children = totalChildren;
    if (!g_child_pids) {
        perror("calloc");
        cleanup_and_exit(0);
    }

    int idx = 0;

    /* fork parents */
    /* Dear Old Dad always exists */
    pid_t p = fork();
    if (p < 0) {
        perror("fork dad");
        cleanup_and_exit(0);
    } else if (p == 0) {
        /* child: Dad */
        dear_old_dad(g_shm_ptr, g_sem_id);
        exit(0);
    } else {
        g_child_pids[idx++] = p;
    }

    /* Lovable Mom if requested */
    if (numParents == 2) {
        pid_t pm = fork();
        if (pm < 0) {
            perror("fork mom");
            cleanup_and_exit(0);
        } else if (pm == 0) {
            lovable_mom(g_shm_ptr, g_sem_id);
            exit(0);
        } else {
            g_child_pids[idx++] = pm;
        }
    }

    /* fork Poor Students */
    for (int i = 0; i < numStudents; ++i) {
        pid_t ps = fork();
        if (ps < 0) {
            perror("fork student");
            cleanup_and_exit(0);
        } else if (ps == 0) {
            poor_student(g_shm_ptr, g_sem_id);
            exit(0);
        } else {
            g_child_pids[idx++] = ps;
        }
    }

    /* Controller prints PIDs and waits for SIGINT to cleanup */
    printf("Controller: started with shared memory id=%d, sem id=%d\n", g_shm_id, g_sem_id);
    printf("Controller: children PIDs:\n");
    for (int i = 0; i < totalChildren; ++i) {
        printf("  [%d] PID=%d\n", i, g_child_pids[i]);
    }
    printf("Controller: To stop, press Ctrl-C (SIGINT) or send SIGINT to PID %d\n", getpid());
    fflush(stdout);

    /* parent waits forever; cleanup occurs on SIGINT or SIGTERM */
    while (1) {
        pause();
    }

    /* never reached, but keep compiler happy */
    return 0;
}
