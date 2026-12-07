### Thread groups and futexes

`struct user_process` is the M49 thread group. The address-space root and
tagged CR3, VMAs, descriptor table, VFS root, namespaces, uid/gid,
capabilities, seccomp mask, signal dispositions, and group-directed pending set
stay shared. `struct user_thread threads[USER_MAX_THREADS]` holds the
per-thread state: `tid`, scheduler slot, leader flag, FS base, clear-tid
address, blocked mask, thread pending set, signal cookie and active frame, stop
state, shadow-stack window, and startup syscall frame. `USER_MAX_THREADS` is 8,
including the leader; a ninth live thread makes `clone` return `-EAGAIN`.

`user_clone_current()` validates the flags, stack, clear-tid pointer, and TLS
base, allocates a thread record and scheduler slot, copies the caller's syscall
frame with `rax = 0` and `rsp = child_stack`, and publishes the thread. The
child enters `user_clone_thread_entry()`, adopts the per-thread FS base, and
returns to user mode through the same frame-restore path as a syscall. `tid` is
the scheduler slot plus one, so the value is unique while the thread is live
but may be reused after exit. `set_tid_address()` records the same clear-tid
word and returns the caller's tid.

Futex state is a fixed 64-entry global waiter table keyed by
`(user_process *, user address)`. `FUTEX_WAIT` validates a 4-byte aligned
address, copies the 32-bit word, returns `-EAGAIN` on a mismatch, publishes the
waiter under the futex lock, rechecks the word, and then blocks by yielding
until a wake flag, a TSC deadline, or a deliverable signal ends the wait. The
publish-then-recheck order closes the lost-wakeup window. `FUTEX_WAKE` marks up
to the requested number of matching waiters and returns the count. A
`CLONE_CHILD_CLEARTID` or `set_tid_address` exit stores zero to the user word
before waking it, and `user_futex_thread_exit()` removes any remaining waiters
owned by the exiting thread. Timeouts are clamped to 24 hours and the wait
returns `-ETIMEDOUT`; a zero timeout waits until woken or interrupted.

Thread exit is per thread. `user_thread_finish()` records the leader's status,
clears the join word, removes futex waiters, decrements `live_threads`, and
marks the group `completed` only on the last exit. The leader's scheduler slot
is retained until `waitpid`; non-leader slots carry `auto_release` and are
recycled once the scheduler has actually switched away from them. `fork` and
`execve` check `user_group_single_threaded()` and return `-EAGAIN` without
touching the image when more than one thread is live.
