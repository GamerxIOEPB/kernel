#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#include <uapi/revocation.h>

/*
 * M45 revocation tool.
 *
 * The kernel loads one argument string, so both commands arrive in argv[0]:
 *   revocationctl apply /mnt/revocations.bundle
 *   revocationctl status
 *
 * A successful apply prints the post-call serial. Status also prints the
 * compiled-in revocation public-key fingerprint so an operator can compare it
 * with the offline signing key out of band.
 */

static size_t ctl_strlen(const char *text)
{
    size_t length = 0u;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static bool ctl_starts_with(const char *text, const char *prefix)
{
    while (*prefix != '\0') {
        if (*text != *prefix) {
            return false;
        }
        text++;
        prefix++;
    }
    return true;
}

static long ctl_print(const char *text)
{
    return user_write(UAPI_STDOUT_FILENO, text, ctl_strlen(text));
}

static size_t ctl_decimal(char *buffer, size_t length, uint64_t value)
{
    char digits[24];
    size_t count = 0u;

    if (value == 0u) {
        buffer[length++] = '0';
        return length;
    }
    while (value != 0u && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count != 0u) {
        buffer[length++] = digits[--count];
    }
    return length;
}

static size_t ctl_hex(char *buffer, size_t length, const uint8_t *bytes,
                      size_t count)
{
    static const char hex[] = "0123456789abcdef";

    for (size_t i = 0u; i < count; i++) {
        buffer[length++] = hex[bytes[i] >> 4];
        buffer[length++] = hex[bytes[i] & 0x0fu];
    }
    return length;
}

static void ctl_status_report(const struct uapi_revocation_status *status)
{
    static char line[256];
    size_t length = 0u;

    static const char prefix[] = "revocationctl status serial=";
    static const char applied[] = " applied=";
    static const char denied[] = " denied=";
    static const char entries[] = " entries=";
    static const char version[] = " version=";
    static const char fingerprint[] = " key_sha256=";
    static const char newline[] = "\n";

    for (size_t i = 0u; i < sizeof(prefix) - 1u; i++) {
        line[length++] = prefix[i];
    }
    length = ctl_decimal(line, length, status->serial);
    for (size_t i = 0u; i < sizeof(applied) - 1u; i++) {
        line[length++] = applied[i];
    }
    length = ctl_decimal(line, length, status->applied);
    for (size_t i = 0u; i < sizeof(denied) - 1u; i++) {
        line[length++] = denied[i];
    }
    length = ctl_decimal(line, length, status->denied);
    for (size_t i = 0u; i < sizeof(entries) - 1u; i++) {
        line[length++] = entries[i];
    }
    length = ctl_decimal(line, length, status->entries);
    for (size_t i = 0u; i < sizeof(version) - 1u; i++) {
        line[length++] = version[i];
    }
    length = ctl_decimal(line, length, status->format_version);
    for (size_t i = 0u; i < sizeof(fingerprint) - 1u; i++) {
        line[length++] = fingerprint[i];
    }
    length = ctl_hex(line, length, status->key_fingerprint,
                     sizeof(status->key_fingerprint));
    for (size_t i = 0u; i < sizeof(newline) - 1u; i++) {
        line[length++] = newline[i];
    }
    (void)user_write(UAPI_STDOUT_FILENO, line, length);
}

int user_main(long argc, char **argv)
{
    struct uapi_revocation_status status;
    const char *command;
    long result;

    if (argc != 1 || argv == NULL || argv[0] == NULL) {
        return 10;
    }
    command = argv[0];

    if (ctl_starts_with(command, "status")) {
        if (command[6] != '\0') {
            return 11;
        }
        result = user_revocation_apply(NULL, &status);
        if (result != 0) {
            return 12;
        }
        ctl_status_report(&status);
        return 0;
    }

    if (ctl_starts_with(command, "apply ")) {
        const char *path = command + 6;

        if (*path == '\0') {
            return 13;
        }
        result = user_revocation_apply(path, &status);
        if (result != 0) {
            return 14;
        }
        ctl_status_report(&status);
        return 0;
    }

    (void)ctl_print("revocationctl: usage: apply <path> | status\n");
    return 15;
}
