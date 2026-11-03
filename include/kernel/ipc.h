#ifndef KERNEL_IPC_H
#define KERNEL_IPC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/ns.h>

#define IPC_MAX_QUEUES 16u
#define IPC_QUEUE_MESSAGES 8u

struct ipc_namespace;

struct ipc_stats {
    uint64_t creates;
    uint64_t lookup_hits;
    uint64_t sends;
    uint64_t receives;
    uint64_t controls;
    uint64_t removes;
    uint64_t full;
    uint64_t namespace_removes;
};

bool ipc_init(void);
void ipc_report(void);
const struct ipc_stats *ipc_get_stats(void);

long ipc_msgget(int32_t key, uint32_t flags);
long ipc_msgsnd(int qid, const void *message, size_t size, uint32_t flags);
long ipc_msgrcv(int qid, void *message, size_t size, int64_t type,
                uint32_t flags);
long ipc_msgctl(int qid, uint32_t command, void *buffer);

void ipc_ns_release(struct ipc_namespace *ns);

#endif /* KERNEL_IPC_H */
