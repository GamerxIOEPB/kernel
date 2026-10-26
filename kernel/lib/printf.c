#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/printf.h>
#include <kernel/serial.h>
#include <kernel/string.h>

struct output_buffer {
    char *buffer;
    size_t size;
    size_t position;
};

enum length_modifier {
    LENGTH_NONE,
    LENGTH_HH,
    LENGTH_H,
    LENGTH_L,
    LENGTH_LL,
    LENGTH_Z,
    LENGTH_T,
    LENGTH_J,
};

static void output_char(struct output_buffer *output, char character)
{
    if (output->size != 0 && output->position + 1 < output->size) {
        output->buffer[output->position] = character;
    }

    if (output->position != SIZE_MAX) {
        output->position++;
    }
}

static void output_repeat(struct output_buffer *output, char character, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        output_char(output, character);
    }
}

static char digit_character(uint32_t digit, bool uppercase)
{
    if (digit < 10) {
        return (char)('0' + digit);
    }

    return (char)((uppercase ? 'A' : 'a') + (digit - 10));
}

static void output_number(struct output_buffer *output, uint64_t value,
                          char sign, unsigned int base, bool uppercase,
                          bool alternate, bool force_prefix, int width,
                          int precision, bool left_aligned, bool zero_pad)
{
    char digits[64];
    size_t digit_count = 0;
    bool value_is_zero = value == 0;

    if (value_is_zero) {
        digits[digit_count++] = '0';
    } else {
        while (value != 0 && digit_count < sizeof(digits)) {
            digits[digit_count++] = digit_character((uint32_t)(value % base), uppercase);
            value /= base;
        }
    }

    if (precision == 0 && digit_count == 1 && digits[0] == '0') {
        digit_count = 0;
    }

    size_t precision_zeros = 0;
    if (precision > 0 && (size_t)precision > digit_count) {
        precision_zeros = (size_t)precision - digit_count;
    }

    size_t sign_length = sign != '\0' ? 1u : 0u;

    const char *prefix = "";
    size_t prefix_length = 0;
    if (alternate && base == 16 && (!value_is_zero || force_prefix)) {
        prefix = uppercase ? "0X" : "0x";
        prefix_length = 2;
    } else if (alternate && base == 8) {
        /*
         * The alternate octal form guarantees a leading zero. If precision
         * has already produced one, adding the prefix would add a second
         * superfluous zero.
         */
        bool needs_leading_zero =
            digit_count == 0 ||
            (precision_zeros == 0 && digits[digit_count - 1] != '0');
        if (needs_leading_zero) {
            prefix = "0";
            prefix_length = 1;
        }
    } else if (alternate && base == 2 && (!value_is_zero || force_prefix)) {
        prefix = uppercase ? "0B" : "0b";
        prefix_length = 2;
    }

    size_t number_length = sign_length + prefix_length + precision_zeros + digit_count;
    size_t padding = 0;
    if (width > 0 && (size_t)width > number_length) {
        padding = (size_t)width - number_length;
    }

    if (!left_aligned && !(zero_pad && precision < 0)) {
        output_repeat(output, ' ', padding);
    }

    if (sign_length != 0) {
        output_char(output, sign);
    }
    for (size_t i = 0; i < prefix_length; i++) {
        output_char(output, prefix[i]);
    }

    if (!left_aligned && zero_pad && precision < 0) {
        output_repeat(output, '0', padding);
    }

    output_repeat(output, '0', precision_zeros);

    for (size_t i = digit_count; i > 0; i--) {
        output_char(output, digits[i - 1]);
    }

    if (left_aligned) {
        output_repeat(output, ' ', padding);
    }
}

static void output_string(struct output_buffer *output, const char *string,
                          int width, int precision, bool left_aligned)
{
    if (string == NULL) {
        string = "(null)";
    }

    size_t length = strlen(string);
    if (precision >= 0 && (size_t)precision < length) {
        length = (size_t)precision;
    }

    size_t padding = 0;
    if (width > 0 && (size_t)width > length) {
        padding = (size_t)width - length;
    }

    if (!left_aligned) {
        output_repeat(output, ' ', padding);
    }

    for (size_t i = 0; i < length; i++) {
        output_char(output, string[i]);
    }

    if (left_aligned) {
        output_repeat(output, ' ', padding);
    }
}

static uint64_t read_unsigned(va_list *arguments, enum length_modifier length)
{
    switch (length) {
    case LENGTH_LL:
        return va_arg(*arguments, unsigned long long);
    case LENGTH_L:
        return va_arg(*arguments, unsigned long);
    case LENGTH_Z:
        return va_arg(*arguments, size_t);
    case LENGTH_T:
        return va_arg(*arguments, size_t);
    case LENGTH_J:
        return va_arg(*arguments, uintmax_t);
    case LENGTH_NONE:
    case LENGTH_H:
    case LENGTH_HH:
    default:
        return va_arg(*arguments, unsigned int);
    }
}

static int64_t read_signed(va_list *arguments, enum length_modifier length)
{
    switch (length) {
    case LENGTH_LL:
        return va_arg(*arguments, long long);
    case LENGTH_L:
        return va_arg(*arguments, long);
    case LENGTH_Z:
        return va_arg(*arguments, ptrdiff_t);
    case LENGTH_T:
        return va_arg(*arguments, ptrdiff_t);
    case LENGTH_J:
        return va_arg(*arguments, intmax_t);
    case LENGTH_NONE:
    case LENGTH_H:
    case LENGTH_HH:
    default:
        return va_arg(*arguments, int);
    }
}

int kvsnprintf(char *buffer, size_t size, const char *format, va_list arguments)
{
    struct output_buffer output = {
        .buffer = buffer,
        .size = buffer != NULL ? size : 0,
        .position = 0,
    };

    if (format == NULL) {
        if (buffer != NULL && size != 0) {
            buffer[0] = '\0';
        }
        return 0;
    }

    va_list cursor_arguments;
    va_copy(cursor_arguments, arguments);

    for (const char *cursor = format; *cursor != '\0'; cursor++) {
        if (*cursor != '%') {
            output_char(&output, *cursor);
            continue;
        }

        cursor++;
        if (*cursor == '%') {
            output_char(&output, '%');
            continue;
        }

        bool left_aligned = false;
        bool zero_pad = false;
        bool alternate = false;
        bool plus_sign = false;
        bool space_sign = false;

        for (;;) {
            if (*cursor == '-') {
                left_aligned = true;
            } else if (*cursor == '0') {
                zero_pad = true;
            } else if (*cursor == '#') {
                alternate = true;
            } else if (*cursor == '+') {
                plus_sign = true;
            } else if (*cursor == ' ') {
                space_sign = true;
            } else {
                break;
            }
            cursor++;
        }

        int width = 0;
        while (*cursor >= '0' && *cursor <= '9') {
            if (width < 1000000) {
                width = width * 10 + (*cursor - '0');
            }
            cursor++;
        }

        int precision = -1;
        if (*cursor == '.') {
            cursor++;
            precision = 0;
            while (*cursor >= '0' && *cursor <= '9') {
                if (precision < 1000000) {
                    precision = precision * 10 + (*cursor - '0');
                }
                cursor++;
            }
        }

        enum length_modifier length = LENGTH_NONE;
        if (*cursor == 'h') {
            cursor++;
            if (*cursor == 'h') {
                length = LENGTH_HH;
                cursor++;
            } else {
                length = LENGTH_H;
            }
        } else if (*cursor == 'l') {
            cursor++;
            if (*cursor == 'l') {
                length = LENGTH_LL;
                cursor++;
            } else {
                length = LENGTH_L;
            }
        } else if (*cursor == 'z') {
            length = LENGTH_Z;
            cursor++;
        } else if (*cursor == 't') {
            length = LENGTH_T;
            cursor++;
        } else if (*cursor == 'j') {
            length = LENGTH_J;
            cursor++;
        }

        char conversion = *cursor;
        if (conversion == '\0') {
            output_char(&output, '%');
            break;
        }

        switch (conversion) {
        case 'd':
        case 'i': {
            int64_t signed_value = read_signed(&cursor_arguments, length);
            bool negative = signed_value < 0;
            uint64_t magnitude;
            char sign = '\0';

            if (negative) {
                magnitude = (uint64_t)(-(signed_value + 1)) + 1u;
                sign = '-';
            } else {
                magnitude = (uint64_t)signed_value;
                if (plus_sign) {
                    sign = '+';
                } else if (space_sign) {
                    sign = ' ';
                }
            }

            output_number(&output, magnitude, sign, 10, false, false, false,
                          width, precision, left_aligned, zero_pad);
            break;
        }
        case 'u':
            output_number(&output, read_unsigned(&cursor_arguments, length), '\0',
                          10, false, false, false, width, precision,
                          left_aligned, zero_pad);
            break;
        case 'x':
            output_number(&output, read_unsigned(&cursor_arguments, length), '\0',
                          16, false, alternate, false, width, precision,
                          left_aligned, zero_pad);
            break;
        case 'X':
            output_number(&output, read_unsigned(&cursor_arguments, length), '\0',
                          16, true, alternate, false, width, precision,
                          left_aligned, zero_pad);
            break;
        case 'o':
            output_number(&output, read_unsigned(&cursor_arguments, length), '\0',
                          8, false, alternate, false, width, precision,
                          left_aligned, zero_pad);
            break;
        case 'b':
            output_number(&output, read_unsigned(&cursor_arguments, length), '\0',
                          2, false, alternate, false, width, precision,
                          left_aligned, zero_pad);
            break;
        case 'p': {
            uintptr_t pointer = va_arg(cursor_arguments, uintptr_t);
            output_number(&output, (uint64_t)pointer, '\0', 16, false, true, true,
                          width > 0 ? width : (int)(sizeof(void *) * 2 + 2),
                          precision, left_aligned, true);
            break;
        }
        case 'c': {
            char character = (char)va_arg(cursor_arguments, int);
            output_string(&output, (char[2]){character, '\0'}, width, precision,
                          left_aligned);
            break;
        }
        case 's':
            output_string(&output, va_arg(cursor_arguments, const char *), width,
                          precision, left_aligned);
            break;
        default:
            output_char(&output, '%');
            output_char(&output, conversion);
            break;
        }
    }

    va_end(cursor_arguments);

    if (output.buffer != NULL && output.size != 0) {
        size_t terminator = output.position;
        if (terminator >= output.size) {
            terminator = output.size - 1;
        }
        output.buffer[terminator] = '\0';
    }

    if (output.position > (size_t)INT_MAX) {
        return INT_MAX;
    }

    return (int)output.position;
}

int ksnprintf(char *buffer, size_t size, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    int result = kvsnprintf(buffer, size, format, arguments);
    va_end(arguments);
    return result;
}

int kprintf(const char *format, ...)
{
    char buffer[1024];
    va_list arguments;

    va_start(arguments, format);
    int result = kvsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);

    size_t length = (size_t)result;
    if (length >= sizeof(buffer)) {
        length = sizeof(buffer) - 1;
    }
    serial_write_len(buffer, length);

    return result;
}
