#include <app.h>
#include <userlib.h>

/*
 * The SysV process stack places envp immediately after the NULL argv
 * terminator. start.c does not change user_main()'s long-standing signature,
 * so it publishes the vector here for probes that need the environment (M47
 * exec validation).
 */
char **user_envp;

/*
 * Userland canary failure. The child that deliberately corrupts its stack in
 * m20test exits with this status so the kernel-side test can prove the check
 * fired in ring 3. Keep the function uninstrumented: its caller's guard is
 * already known bad.
 */
void __stack_chk_fail(void) __attribute__((noreturn, no_stack_protector));
void __stack_chk_fail(void)
{
    user_exit(UAPI_USER_STACK_GUARD_FAILURE);
}

void user_start_c(long argc, char **argv)
{
    int status;

    user_envp = argv + argc + 1;
    status = user_main(argc, argv);
    user_exit(status);
}
