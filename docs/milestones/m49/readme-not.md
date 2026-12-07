## What M49 does not do

M49 implements a bounded raw thread and futex subset, not a POSIX threads
library. There is no pthread API, thread-local-storage ABI beyond a raw
`CLONE_SETTLS` FS base, thread-directed signal syscall, per-thread credential
or namespace set, thread groups beyond one process, or thread migration after
creation. `fork` and `execve` from a multi-threaded process are refused with
`-EAGAIN` rather than implemented. Futexes support only 32-bit wait/wake:
there are no robust futexes, priority inheritance, requeue/waitbits, PI or
shared/private flag distinctions, or 64-bit futexes. The scheduler is the
existing EEVDF policy with a 10 ms tick; M49 removes the BSP pin and proves
multi-CPU execution, but adds no load balancing, affinity mask, real-time
class, or FPU context. The 64-waiter table and eight-thread group are fixed
bounds, and a full table returns `-EAGAIN`.
