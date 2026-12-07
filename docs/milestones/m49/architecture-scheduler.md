#### User threads on multiple CPUs

There is no load balancing, migration after creation, CPU affinity mask,
real-time or deadline scheduling class, bandwidth control, cgroup accounting,
sleep/wakeup queue, blocking wait with timeout, or FPU state. A blocked thread
is simply not runnable; the tests and `waitpid` wait by spinning with
interrupts enabled, not by sleeping. Slices are weighted virtual-time requests
rather than hard timers, and the 100 Hz tick bounds preemption resolution to
10 ms. M49 schedules user threads on any online CPU, so address-space context
is no longer limited to the BSP: `sched_create_user()` records the owning
process, thread record, CR3, user FS base, and PL3 SSP, and the switch path
restores them. A finished non-leader slot is detached with `auto_release`;
the leader slot remains `THREAD_FINISHED` until `waitpid` reaps the group.
Because the scheduler publishes `current` before the assembly switch, an
`on_cpu` flag is cleared by the incoming thread after the stack switch; slot
retirement and canary rotation wait for that flag rather than for `current`
alone.

An ordinary yield keeps EEVDF's normal pick. A wait-loop yield
(`sched_yield_idle()`) that finds nothing else runnable parks the waiter on
idle and marks it; the next idle-return pick prefers a different runnable
entity over that marked waiter. This prevents a wait loop that yields
immediately from keeping its virtual runtime low and starving the thread it
waits for.
