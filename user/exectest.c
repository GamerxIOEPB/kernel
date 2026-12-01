#include <app.h>
#include <userlib.h>

/*
 * M47 execve probe.
 *
 * The kernel runs this image as /bin/exectest with argv[0] naming the
 * scenario. Each scenario exercises one execve contract and, when it expects
 * success, replaces itself with /bin/exectarget (a byte-identical copy of
 * this ELF). The target side validates the new argv/env/descriptor state and
 * exits with a status that the kernel test asserts on.
 *
 * Keeping one binary for both roles lets the target checks run in the new
 * image without adding another user build target.
 */

#define M47_EXPECT_ENOENT 2
#define M47_EXPECT_ENOEXEC 8
#define M47_EXPECT_EBADF 9
#define M47_EXPECT_EACCES 13
#define M47_EXPECT_EFAULT 14
#define M47_EXPECT_E2BIG 7

#define M47_LONG_STRING 127u
#define M47_ARGV_COUNT 16u

static int m47_streq(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return 0;
    }
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static int m47_starts_with(const char *text, const char *prefix)
{
    while (*prefix != '\0') {
        if (*text != *prefix) {
            return 0;
        }
        text++;
        prefix++;
    }
    return 1;
}

static void m47_format_ulong(char *destination, unsigned long value)
{
    char digits[32];
    unsigned int count = 0;

    if (value == 0) {
        destination[0] = '0';
        destination[1] = '\0';
        return;
    }
    while (value != 0 && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count > 0) {
        *destination++ = digits[--count];
    }
    *destination = '\0';
}

static unsigned long m47_parse_ulong(const char *text)
{
    unsigned long value = 0;

    if (text == NULL) {
        return 0;
    }
    while (*text >= '0' && *text <= '9') {
        value = value * 10u + (unsigned long)(*text - '0');
        text++;
    }
    return value;
}

static void m47_make_pid_env(char *buffer, size_t size)
{
    static const char prefix[] = "M47_PID=";
    unsigned int index = 0;

    while (index + 1u < sizeof(prefix) && index + 1u < size) {
        buffer[index] = prefix[index];
        index++;
    }
    buffer[index] = '\0';
    m47_format_ulong(buffer + index, (unsigned long)user_getpid());
}

static int m47_target_pid_ok(char *const envp[])
{
    static const char prefix[] = "M47_PID=";
    char pid_buffer[32];
    unsigned long expected;
    char *const *cursor;

    if (envp == NULL) {
        return 0;
    }
    for (cursor = envp; *cursor != NULL; cursor++) {
        if (m47_starts_with(*cursor, prefix)) {
            expected = m47_parse_ulong(*cursor + sizeof(prefix) - 1u);
            m47_format_ulong(pid_buffer, (unsigned long)user_getpid());
            return expected == m47_parse_ulong(pid_buffer);
        }
    }
    return 0;
}

static int m47_fill_long_string(char *buffer, char value)
{
    for (unsigned int i = 0; i < M47_LONG_STRING; i++) {
        buffer[i] = value;
    }
    buffer[M47_LONG_STRING] = '\0';
    return 0;
}

static int m47_target_basic(long argc, char **argv, char *const envp[])
{
    if (argc != 2 || !m47_streq(argv[1], "basic") ||
        !m47_target_pid_ok(envp)) {
        return 101;
    }
    if (!m47_streq(envp[0], "M47=basic") ||
        !m47_streq(envp[1], "SPACE=two words") || envp[3] != NULL) {
        return 102;
    }
    return 0;
}

static int m47_target_argv(long argc, char **argv, char *const envp[])
{
    char expected[M47_LONG_STRING + 1];

    if (argc != (long)M47_ARGV_COUNT || argv[0] == NULL ||
        !m47_streq(argv[0], "exectarget") ||
        !m47_streq(argv[1], "argv") || !m47_streq(argv[2], "") ||
        !m47_streq(argv[3], "two words") || !m47_streq(argv[4], "a=b=c")) {
        return 111;
    }
    (void)m47_fill_long_string(expected, 'x');
    if (!m47_streq(argv[15], expected) || argv[16] != NULL) {
        return 112;
    }
    if (envp == NULL || !m47_target_pid_ok(envp) ||
        !m47_streq(envp[1], "") || !m47_streq(envp[2], "SPACE=two words")) {
        return 113;
    }
    (void)m47_fill_long_string(expected, 'y');
    if (!m47_streq(envp[15], expected) || envp[16] != NULL) {
        return 114;
    }
    return 0;
}

static int m47_target_fd(long argc, char **argv, char *const envp[])
{
    int keep_fd;
    int gone_fd;
    char buffer[8];
    long result;

    if (argc != 4 || !m47_streq(argv[1], "fd") ||
        !m47_target_pid_ok(envp)) {
        return 121;
    }
    keep_fd = (int)m47_parse_ulong(argv[2]);
    gone_fd = (int)m47_parse_ulong(argv[3]);
    if (keep_fd < 3 || gone_fd < 3 || keep_fd == gone_fd) {
        return 122;
    }
    result = user_read(keep_fd, buffer, sizeof(buffer));
    if (result <= 0) {
        return 123;
    }
    result = user_read(gone_fd, buffer, sizeof(buffer));
    if (result != -M47_EXPECT_EBADF) {
        return 124;
    }
    return 0;
}

static int m47_target_simple(long argc, char **argv, char *const envp[],
                             const char *scenario)
{
    if (argc < 2 || !m47_streq(argv[1], scenario) ||
        !m47_target_pid_ok(envp)) {
        return 131;
    }
    return 0;
}

static int m47_target_immutable(long argc, char **argv, char *const envp[])
{
    struct uapi_stat status;
    int fd;
    long result;

    result = m47_target_simple(argc, argv, envp, "immutable");
    if (result != 0) {
        return result;
    }

    /*
     * The running image was copied into private pages before the commit.
     * Truncating the backing initramfs file must not disturb it.
     */
    fd = (int)user_open("/bin/execmutable", UAPI_O_WRONLY | UAPI_O_TRUNC, 0);
    if (fd < 0) {
        return 132;
    }
    result = user_stat("/bin/execmutable", &status);
    if (result != 0 || status.size != 0u) {
        user_close(fd);
        return 133;
    }
    user_close(fd);

    /* Keep executing after the file has changed. */
    for (unsigned int i = 0; i < 4096u; i++) {
        if (user_getpid() <= 0) {
            return 134;
        }
    }
    return 0;
}

static int m47_target(long argc, char **argv, char *const envp[])
{
    if (argc == 0) {
        /* execve(path, NULL, NULL): an empty vector reaches _start as argc=0. */
        return 0;
    }
    if (argc < 2) {
        return 140;
    }
    if (m47_streq(argv[0], "exectarget")) {
        if (m47_streq(argv[1], "basic")) {
            return m47_target_basic(argc, argv, envp);
        }
        if (m47_streq(argv[1], "argv")) {
            return m47_target_argv(argc, argv, envp);
        }
        if (m47_streq(argv[1], "fd")) {
            return m47_target_fd(argc, argv, envp);
        }
        if (m47_streq(argv[1], "after-fail") ||
            m47_streq(argv[1], "perm")) {
            return m47_target_simple(argc, argv, envp, argv[1]);
        }
        if (m47_streq(argv[1], "immutable")) {
            return m47_target_immutable(argc, argv, envp);
        }
        return 141;
    }
    return -1;
}

static int m47_exec_or_bail(const char *path, const char *const argv[],
                            const char *const envp[])
{
    long result = user_execve(path, argv, envp);

    if (result < 0 && result >= -64) {
        return 60 + (int)(-result);
    }
    return 61;
}

static int m47_basic(void)
{
    char pid_env[32];
    const char *argv[] = {"exectarget", "basic", NULL};
    const char *envp[] = {"M47=basic", "SPACE=two words", pid_env, NULL};

    m47_make_pid_env(pid_env, sizeof(pid_env));
    return m47_exec_or_bail("/bin/exectarget", argv, envp);
}

static int m47_argv_ok(void)
{
    static const char *const fixed_args[] = {
        "exectarget", "argv", "", "two words", "a=b=c", "arg5", "arg6",
        "arg7", "arg8", "arg9", "arg10", "arg11", "arg12", "arg13",
        "arg14",
    };
    char long_arg[M47_LONG_STRING + 1];
    char long_env[M47_LONG_STRING + 1];
    char pid_env[32];
    const char *argv[M47_ARGV_COUNT + 1];
    const char *envp[M47_ARGV_COUNT + 1];

    (void)m47_fill_long_string(long_arg, 'x');
    (void)m47_fill_long_string(long_env, 'y');
    for (unsigned int i = 0; i < M47_ARGV_COUNT - 1u; i++) {
        argv[i] = (char *)fixed_args[i];
    }
    argv[M47_ARGV_COUNT - 1u] = long_arg;
    argv[M47_ARGV_COUNT] = NULL;

    m47_make_pid_env(pid_env, sizeof(pid_env));
    envp[0] = pid_env;
    envp[1] = "";
    envp[2] = "SPACE=two words";
    for (unsigned int i = 3; i < M47_ARGV_COUNT - 1u; i++) {
        envp[i] = "E=value";
    }
    envp[M47_ARGV_COUNT - 1u] = long_env;
    envp[M47_ARGV_COUNT] = NULL;

    return m47_exec_or_bail("/bin/exectarget", argv, envp);
}

static int m47_argv_big(void)
{
    char long_string[UAPI_EXEC_MAX_STRING + 1];
    const char *argv[UAPI_EXEC_MAX_ARGS + 2];
    const char *envp[UAPI_EXEC_MAX_ENV + 2];
    const char *small_argv[] = {"arg", NULL};
    const char *long_argv[] = {long_string, NULL};
    long result;

    for (unsigned int i = 0; i < UAPI_EXEC_MAX_ARGS + 1u; i++) {
        argv[i] = "arg";
    }
    argv[UAPI_EXEC_MAX_ARGS + 1u] = NULL;
    result = user_execve("/bin/exectarget", argv, NULL);
    if (result != -M47_EXPECT_E2BIG) {
        return 150;
    }

    for (unsigned int i = 0; i < UAPI_EXEC_MAX_ENV + 1u; i++) {
        envp[i] = "E=value";
    }
    envp[UAPI_EXEC_MAX_ENV + 1u] = NULL;
    result = user_execve("/bin/exectarget", small_argv, envp);
    if (result != -M47_EXPECT_E2BIG) {
        return 151;
    }

    for (unsigned int i = 0; i < sizeof(long_string) - 1u; i++) {
        long_string[i] = 'z';
    }
    long_string[sizeof(long_string) - 1u] = '\0';
    result = user_execve("/bin/exectarget", long_argv, NULL);
    if (result != -M47_EXPECT_E2BIG) {
        return 152;
    }
    return 0;
}

static int m47_argv_empty(void)
{
    long result = user_execve("/bin/exectarget", NULL, NULL);

    if (result < 0) {
        return 160 + (int)(-result);
    }
    return 161;
}

static int m47_fd(void)
{
    int keep_fd;
    int gone_fd;
    char keep_buffer[16];
    char gone_buffer[16];
    char keep_text[16];
    char gone_text[16];
    char pid_env[32];
    const char *argv[] = {"exectarget", "fd", keep_text, gone_text, NULL};
    const char *envp[] = {pid_env, NULL};

    keep_fd = (int)user_open("/etc/motd", UAPI_O_RDONLY, 0);
    gone_fd = (int)user_open("/etc/motd", UAPI_O_RDONLY | UAPI_O_CLOEXEC, 0);
    if (keep_fd < 3 || gone_fd < 3) {
        return 170;
    }
    if (user_read(keep_fd, keep_buffer, sizeof(keep_buffer)) <= 0 ||
        user_read(gone_fd, gone_buffer, sizeof(gone_buffer)) <= 0) {
        return 171;
    }
    m47_format_ulong(keep_text, (unsigned long)keep_fd);
    m47_format_ulong(gone_text, (unsigned long)gone_fd);
    m47_make_pid_env(pid_env, sizeof(pid_env));
    return m47_exec_or_bail("/bin/exectarget", argv, envp);
}

static int m47_fd_fail(void)
{
    char buffer[8];
    const char *argv[] = {"exectarget", NULL};
    const char *envp[] = {NULL};
    long result;
    int fd;

    fd = (int)user_open("/etc/motd", UAPI_O_RDONLY | UAPI_O_CLOEXEC, 0);
    if (fd < 3) {
        return 175;
    }
    result = user_execve("/bin/execbad", argv, envp);
    if (result != -M47_EXPECT_ENOEXEC) {
        return 176;
    }
    if (user_read(fd, buffer, sizeof(buffer)) <= 0) {
        return 177;
    }
    if (user_close(fd) != 0) {
        return 178;
    }
    return 0;
}

static int m47_fail(void)
{
    char pid_env[32];
    const char *argv[] = {"exectarget", "after-fail", NULL};
    const char *envp[] = {pid_env, NULL};
    long pid = user_getpid();
    long result;

    m47_make_pid_env(pid_env, sizeof(pid_env));
    result = user_execve("/no/such/image", argv, envp);
    if (result != -M47_EXPECT_ENOENT) {
        return 180;
    }
    result = user_execve("/bin/execbad", argv, envp);
    if (result != -M47_EXPECT_ENOEXEC) {
        return 181;
    }
    result = user_execve("/bin/execwx", argv, envp);
    if (result != -M47_EXPECT_ENOEXEC) {
        return 182;
    }
    result = user_execve((const char *)0xdead0000u, argv, envp);
    if (result != -M47_EXPECT_EFAULT) {
        return 183;
    }
    result = user_execve("/bin/exectarget",
                         (const char *const *)0xdead0000u, envp);
    if (result != -M47_EXPECT_EFAULT) {
        return 184;
    }
    if (user_getpid() != pid) {
        return 185;
    }

    /* The old image must still own its stack and descriptor table. */
    if (user_execve("/bin/exectarget", argv, envp) < 0) {
        return 186;
    }
    return 187;
}

static int m47_perm(void)
{
    char pid_env[32];
    const char *argv[] = {"exectarget", "perm", NULL};
    const char *envp[] = {pid_env, NULL};
    const char *empty_env[] = {NULL};
    long result;

    m47_make_pid_env(pid_env, sizeof(pid_env));
    result = user_execve("/bin/execnoexec", argv, empty_env);
    if (result != -M47_EXPECT_EACCES) {
        return 190;
    }
    result = user_execve("/bin", argv, empty_env);
    if (result != -M47_EXPECT_EACCES) {
        return 191;
    }
    if (user_chroot("/mnt") != 0) {
        return 192;
    }
    return m47_exec_or_bail("/exectarget", argv, envp);
}

static int m47_immutable(void)
{
    char pid_env[32];
    const char *argv[] = {"exectarget", "immutable", NULL};
    const char *envp[] = {pid_env, NULL};

    m47_make_pid_env(pid_env, sizeof(pid_env));
    return m47_exec_or_bail("/bin/execmutable", argv, envp);
}

int user_main(long argc, char **argv)
{
    if (argc > 0 && m47_streq(argv[0], "exectarget")) {
        return m47_target(argc, argv, user_envp);
    }
    if (argc == 0) {
        return 0;
    }
    if (m47_streq(argv[0], "m47-basic")) {
        return m47_basic();
    }
    if (m47_streq(argv[0], "m47-argv")) {
        return m47_argv_ok();
    }
    if (m47_streq(argv[0], "m47-argv-big")) {
        return m47_argv_big();
    }
    if (m47_streq(argv[0], "m47-argv-empty")) {
        return m47_argv_empty();
    }
    if (m47_streq(argv[0], "m47-fd")) {
        return m47_fd();
    }
    if (m47_streq(argv[0], "m47-fd-fail")) {
        return m47_fd_fail();
    }
    if (m47_streq(argv[0], "m47-fail")) {
        return m47_fail();
    }
    if (m47_streq(argv[0], "m47-perm")) {
        return m47_perm();
    }
    if (m47_streq(argv[0], "m47-immutable")) {
        return m47_immutable();
    }
    return 200;
}
