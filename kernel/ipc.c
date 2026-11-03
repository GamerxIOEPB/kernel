#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <kernel/ipc.h>
#include <kernel/log.h>
#include <kernel/ns.h>
#include <kernel/spinlock.h>
#include <kernel/string.h>
#include <kernel/user.h>

struct ipc_message {
    bool used;
    int64_t type;
    size_t length;
    uint8_t data[UAPI_MSGMAX];
};

struct ipc_queue {
    bool used;
    struct ipc_namespace *ns;
    int32_t key;
    int id;
    uint32_t mode;
    uint32_t qbytes;
    uint32_t count;
    size_t bytes;
    uint32_t last_sender;
    uint32_t last_receiver;
    struct ipc_message messages[IPC_QUEUE_MESSAGES];
};

static struct ipc_queue queues[IPC_MAX_QUEUES];
static struct spinlock ipc_lock = SPINLOCK_INITIALIZER;
static struct ipc_stats statistics;
static int next_queue_id = 1;
static bool initialized;

const struct ipc_stats *ipc_get_stats(void)
{
    return &statistics;
}

bool ipc_init(void)
{
    if (initialized) {
        return true;
    }
    memset(queues, 0, sizeof(queues));
    memset(&statistics, 0, sizeof(statistics));
    spinlock_init(&ipc_lock);
    next_queue_id = 1;
    initialized = true;
    return true;
}

static struct ipc_queue *ipc_queue_find_locked(int qid,
                                               struct ipc_namespace *ns)
{
    if (ns == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < IPC_MAX_QUEUES; i++) {
        if (queues[i].used && queues[i].ns == ns && queues[i].id == qid) {
            return &queues[i];
        }
    }
    return NULL;
}

static struct ipc_queue *ipc_queue_find_key_locked(int32_t key,
                                                   struct ipc_namespace *ns)
{
    if (ns == NULL || key == UAPI_IPC_PRIVATE) {
        return NULL;
    }
    for (uint32_t i = 0; i < IPC_MAX_QUEUES; i++) {
        if (queues[i].used && queues[i].ns == ns && queues[i].key == key) {
            return &queues[i];
        }
    }
    return NULL;
}

static struct ipc_queue *ipc_queue_alloc_locked(struct ipc_namespace *ns,
                                                int32_t key, uint32_t mode)
{
    struct ipc_queue *queue = NULL;

    for (uint32_t i = 0; i < IPC_MAX_QUEUES; i++) {
        if (!queues[i].used) {
            queue = &queues[i];
            break;
        }
    }
    if (queue == NULL || next_queue_id <= 0) {
        return NULL;
    }
    memset(queue, 0, sizeof(*queue));
    queue->used = true;
    queue->ns = ns;
    queue->key = key;
    queue->id = next_queue_id++;
    queue->mode = mode & 0777u;
    queue->qbytes = UAPI_MSGMNB;
    statistics.creates++;
    return queue;
}

static void ipc_queue_clear_locked(struct ipc_queue *queue)
{
    if (queue == NULL) {
        return;
    }
    memset(queue, 0, sizeof(*queue));
}

long ipc_msgget(int32_t key, uint32_t flags)
{
    struct ipc_namespace *ns = ns_current_ipc();
    struct ipc_queue *queue;
    uint64_t lock_flags;
    int qid;

    if (ns == NULL) {
        return -UAPI_EPERM;
    }
    lock_flags = spinlock_lock_irqsave(&ipc_lock);
    queue = ipc_queue_find_key_locked(key, ns);
    if (queue != NULL) {
        if ((flags & UAPI_IPC_CREAT) != 0 &&
            (flags & UAPI_IPC_EXCL) != 0) {
            spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
            return -UAPI_EEXIST;
        }
        statistics.lookup_hits++;
        qid = queue->id;
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return qid;
    }
    if (key != UAPI_IPC_PRIVATE &&
        (flags & UAPI_IPC_CREAT) == 0) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_ENOENT;
    }
    queue = ipc_queue_alloc_locked(ns, key, flags);
    if (queue == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_ENOSPC;
    }
    qid = queue->id;
    spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
    return qid;
}

long ipc_msgsnd(int qid, const void *message, size_t size, uint32_t flags)
{
    struct ipc_namespace *ns = ns_current_ipc();
    struct ipc_queue *queue;
    struct ipc_message *slot = NULL;
    struct {
        int64_t type;
        uint8_t data[UAPI_MSGMAX];
    } incoming;
    struct user_process *process = user_current_process();
    uint64_t lock_flags;

    (void)flags;
    if (message == NULL || size > UAPI_MSGMAX) {
        return -UAPI_E2BIG;
    }
    if (!copy_from_user(&incoming.type, message, sizeof(incoming.type))) {
        return -UAPI_EFAULT;
    }
    if (incoming.type <= 0) {
        return -UAPI_EINVAL;
    }
    if (size != 0 &&
        !copy_from_user(incoming.data,
                        (const uint8_t *)message + sizeof(incoming.type),
                        size)) {
        return -UAPI_EFAULT;
    }
    lock_flags = spinlock_lock_irqsave(&ipc_lock);
    queue = ipc_queue_find_locked(qid, ns);
    if (queue == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EINVAL;
    }
    if (queue->count >= IPC_QUEUE_MESSAGES ||
        size > queue->qbytes - queue->bytes) {
        statistics.full++;
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EAGAIN;
    }
    for (uint32_t i = 0; i < IPC_QUEUE_MESSAGES; i++) {
        if (!queue->messages[i].used) {
            slot = &queue->messages[i];
            break;
        }
    }
    if (slot == NULL) {
        statistics.full++;
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EAGAIN;
    }
    slot->used = true;
    slot->type = incoming.type;
    slot->length = size;
    if (size != 0) {
        memcpy(slot->data, incoming.data, size);
    }
    queue->count++;
    queue->bytes += size;
    queue->last_sender = process != NULL ? (uint32_t)process->pid : 0u;
    statistics.sends++;
    spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
    return 0;
}

static struct ipc_message *ipc_queue_select_locked(struct ipc_queue *queue,
                                                   int64_t type)
{
    if (queue == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < IPC_QUEUE_MESSAGES; i++) {
        struct ipc_message *message = &queue->messages[i];

        if (!message->used) {
            continue;
        }
        if (type == 0 || message->type == type ||
            (type < 0 && message->type <= -type)) {
            return message;
        }
    }
    return NULL;
}

long ipc_msgrcv(int qid, void *message, size_t size, int64_t type,
                uint32_t flags)
{
    struct ipc_namespace *ns = ns_current_ipc();
    struct ipc_queue *queue;
    struct ipc_message *slot;
    struct {
        int64_t type;
        uint8_t data[UAPI_MSGMAX];
    } outgoing;
    struct user_process *process = user_current_process();
    size_t copy_size;
    uint64_t lock_flags;
    long result;

    if (message == NULL) {
        return -UAPI_EFAULT;
    }
    lock_flags = spinlock_lock_irqsave(&ipc_lock);
    queue = ipc_queue_find_locked(qid, ns);
    if (queue == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EINVAL;
    }
    slot = ipc_queue_select_locked(queue, type);
    if (slot == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_ENOMSG;
    }
    if (slot->length > size) {
        if ((flags & UAPI_MSG_NOERROR) == 0) {
            spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
            return -UAPI_E2BIG;
        }
        copy_size = size;
    } else {
        copy_size = slot->length;
    }
    outgoing.type = slot->type;
    if (copy_size != 0) {
        memcpy(outgoing.data, slot->data, copy_size);
    }
    if (queue->bytes >= slot->length) {
        queue->bytes -= slot->length;
    } else {
        queue->bytes = 0;
    }
    slot->used = false;
    slot->length = 0;
    if (queue->count > 0) {
        queue->count--;
    }
    queue->last_receiver = process != NULL ? (uint32_t)process->pid : 0u;
    statistics.receives++;
    result = (long)copy_size;
    spinlock_unlock_irqrestore(&ipc_lock, lock_flags);

    if (!copy_to_user(message, &outgoing.type, sizeof(outgoing.type)) ||
        (copy_size != 0 &&
         !copy_to_user((uint8_t *)message + sizeof(outgoing.type),
                       outgoing.data, copy_size))) {
        return -UAPI_EFAULT;
    }
    return result;
}

long ipc_msgctl(int qid, uint32_t command, void *buffer)
{
    struct ipc_namespace *ns = ns_current_ipc();
    struct ipc_queue *queue;
    struct uapi_msqid_ds description;
    uint64_t lock_flags;

    if (command != UAPI_IPC_STAT && command != UAPI_IPC_RMID) {
        return -UAPI_EINVAL;
    }
    lock_flags = spinlock_lock_irqsave(&ipc_lock);
    queue = ipc_queue_find_locked(qid, ns);
    if (queue == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EINVAL;
    }
    if (command == UAPI_IPC_RMID) {
        ipc_queue_clear_locked(queue);
        statistics.removes++;
        statistics.controls++;
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return 0;
    }
    if (buffer == NULL) {
        spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
        return -UAPI_EFAULT;
    }
    memset(&description, 0, sizeof(description));
    description.msg_perm_mode = queue->mode;
    description.msg_qnum = queue->count;
    description.msg_qbytes = queue->qbytes;
    description.msg_lspid = queue->last_sender;
    description.msg_lrpid = queue->last_receiver;
    statistics.controls++;
    spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
    if (!copy_to_user(buffer, &description, sizeof(description))) {
        return -UAPI_EFAULT;
    }
    return 0;
}

void ipc_ns_release(struct ipc_namespace *ns)
{
    uint64_t lock_flags;
    uint32_t removed = 0;

    if (ns == NULL) {
        return;
    }
    lock_flags = spinlock_lock_irqsave(&ipc_lock);
    for (uint32_t i = 0; i < IPC_MAX_QUEUES; i++) {
        if (queues[i].used && queues[i].ns == ns) {
            ipc_queue_clear_locked(&queues[i]);
            removed++;
        }
    }
    statistics.namespace_removes += removed;
    spinlock_unlock_irqrestore(&ipc_lock, lock_flags);
}

void ipc_report(void)
{
    uint32_t used = 0;

    for (uint32_t i = 0; i < IPC_MAX_QUEUES; i++) {
        used += queues[i].used ? 1u : 0u;
    }
    pr_info("ipc: ready=%u queues=%u creates=%llu sends=%llu receives=%llu removes=%llu",
            initialized ? 1u : 0u, (unsigned int)used,
            (unsigned long long)statistics.creates,
            (unsigned long long)statistics.sends,
            (unsigned long long)statistics.receives,
            (unsigned long long)statistics.removes);
}
