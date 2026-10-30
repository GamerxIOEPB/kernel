#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/acpi_pci.h>
#include <kernel/log.h>
#include <kernel/paging.h>
#include <kernel/string.h>

#define AML_PACKAGE_OP 0x12u
#define AML_BUFFER_OP  0x11u

static struct acpi_pci_route routes[ACPI_PCI_MAX_ROUTES];
static uint32_t route_count;
static bool initialized;

static uint16_t read_u16(const void *base, size_t offset)
{
    uint16_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

static uint32_t read_u32(const void *base, size_t offset)
{
    uint32_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

static uint64_t read_u64(const void *base, size_t offset)
{
    uint64_t value;

    memcpy(&value, (const uint8_t *)base + offset, sizeof(value));
    return value;
}

static bool aml_pkg_length(const uint8_t *data, uint32_t limit,
                           uint32_t *length, uint32_t *consumed)
{
    uint8_t first;
    uint32_t bytes;
    uint32_t value;

    if (data == NULL || length == NULL || consumed == NULL || limit == 0) {
        return false;
    }

    first = data[0];
    bytes = (uint32_t)(first >> 6) + 1u;
    if (limit < bytes) {
        return false;
    }

    if (bytes == 1u) {
        value = (uint32_t)(first & 0x3Fu);
    } else {
        value = (uint32_t)(first & 0x0Fu);
        for (uint32_t i = 1; i < bytes; i++) {
            value |= (uint32_t)data[i] << (4u * i);
        }
    }

    if (value < bytes) {
        return false;
    }
    *length = value;
    *consumed = bytes;
    return true;
}

static bool aml_is_name_start(uint8_t byte)
{
    return (byte >= (uint8_t)'A' && byte <= (uint8_t)'Z') ||
           byte == (uint8_t)'_' || byte == (uint8_t)'\\' ||
           byte == (uint8_t)'^' || byte == 0x2Eu || byte == 0x2Fu;
}

static bool aml_read_name(const uint8_t *data, uint32_t limit, uint32_t *pos,
                          char *name, size_t name_size)
{
    char segment[5] = {0, 0, 0, 0, 0};
    uint32_t cursor;

    if (data == NULL || pos == NULL || name == NULL || name_size < 5u ||
        *pos >= limit) {
        return false;
    }

    cursor = *pos;
    while (cursor < limit &&
           (data[cursor] == (uint8_t)'\\' || data[cursor] == (uint8_t)'^')) {
        cursor++;
    }
    if (cursor >= limit) {
        return false;
    }

    if (data[cursor] == 0x2Eu) {
        cursor++;
        if (cursor + 8u > limit) {
            return false;
        }
        memcpy(segment, data + cursor + 4u, 4u);
        cursor += 8u;
    } else if (data[cursor] == 0x2Fu) {
        uint8_t count;

        cursor++;
        if (cursor >= limit) {
            return false;
        }
        count = data[cursor++];
        if (count == 0u || cursor + (uint32_t)count * 4u > limit) {
            return false;
        }
        for (uint8_t i = 0; i < count; i++) {
            memcpy(segment, data + cursor, 4u);
            cursor += 4u;
        }
    } else {
        if (cursor + 4u > limit) {
            return false;
        }
        memcpy(segment, data + cursor, 4u);
        cursor += 4u;
    }

    segment[4] = '\0';
    memcpy(name, segment, 5u);
    *pos = cursor;
    return true;
}

static bool aml_read_value(const uint8_t *data, uint32_t limit, uint32_t *pos,
                           uint64_t *integer, char *name, size_t name_size,
                           bool *is_name)
{
    uint8_t op;

    if (data == NULL || pos == NULL || integer == NULL || name == NULL ||
        is_name == NULL || *pos >= limit) {
        return false;
    }

    *is_name = false;
    name[0] = '\0';
    op = data[*pos];

    switch (op) {
    case 0x00u:
        *integer = 0;
        (*pos)++;
        return true;
    case 0x01u:
        *integer = 1;
        (*pos)++;
        return true;
    case 0xFFu:
        *integer = UINT64_MAX;
        (*pos)++;
        return true;
    case 0x0Au:
        if (*pos + 2u > limit) {
            return false;
        }
        *integer = data[*pos + 1u];
        *pos += 2u;
        return true;
    case 0x0Bu:
        if (*pos + 3u > limit) {
            return false;
        }
        *integer = read_u16(data, *pos + 1u);
        *pos += 3u;
        return true;
    case 0x0Cu:
        if (*pos + 5u > limit) {
            return false;
        }
        *integer = read_u32(data, *pos + 1u);
        *pos += 5u;
        return true;
    case 0x0Eu:
        if (*pos + 9u > limit) {
            return false;
        }
        *integer = read_u64(data, *pos + 1u);
        *pos += 9u;
        return true;
    case 0x0Du: {
        uint32_t cursor = *pos + 1u;

        while (cursor < limit && data[cursor] != 0u) {
            cursor++;
        }
        if (cursor >= limit) {
            return false;
        }
        *pos = cursor + 1u;
        return true;
    }
    case AML_BUFFER_OP:
    case AML_PACKAGE_OP: {
        uint32_t length;
        uint32_t consumed;
        uint32_t end;

        if (!aml_pkg_length(data + *pos + 1u, limit - *pos - 1u, &length,
                            &consumed)) {
            return false;
        }
        end = *pos + 1u + length;
        if (end > limit) {
            return false;
        }
        *pos = end;
        return true;
    }
    default:
        if (aml_is_name_start(op)) {
            *is_name = true;
            return aml_read_name(data, limit, pos, name, name_size);
        }
        return false;
    }
}

static bool parse_resource_template(const uint8_t *data, uint32_t start,
                                    uint32_t end, uint32_t *gsi,
                                    bool *active_low, bool *level_triggered)
{
    uint32_t pos = start;

    while (pos < end) {
        uint8_t tag = data[pos];

        if ((tag & 0x80u) != 0) {
            uint16_t length;
            uint32_t body;
            uint32_t next;

            if (pos + 3u > end) {
                return false;
            }
            length = read_u16(data, pos + 1u);
            body = pos + 3u;
            if (body + length > end) {
                return false;
            }
            if (tag == 0x89u && length >= 6u) {
                uint8_t flags = data[body];
                uint8_t count = data[body + 1u];

                if (count != 0u) {
                    *gsi = read_u32(data, body + 2u);
                    *active_low = (flags & 0x04u) != 0;
                    *level_triggered = (flags & 0x02u) == 0;
                    return true;
                }
            }
            next = body + length;
            if (next <= pos) {
                return false;
            }
            pos = next;
        } else {
            uint8_t length = (uint8_t)(tag & 0x07u);
            uint32_t body = pos + 1u;
            uint32_t next;

            if (body + length > end) {
                return false;
            }
            if ((tag == 0x22u || tag == 0x23u) && length >= 2u) {
                uint16_t mask = read_u16(data, body);
                uint8_t flags = length >= 3u ? data[body + 2u] : 0u;

                for (uint32_t bit = 0; bit < 16u; bit++) {
                    if ((mask & (uint16_t)(1u << bit)) != 0u) {
                        *gsi = bit;
                        *active_low = (flags & 0x08u) != 0;
                        *level_triggered = (flags & 0x01u) == 0;
                        return true;
                    }
                }
            }
            next = body + length;
            if (next <= pos) {
                return false;
            }
            pos = next;
        }
    }

    return false;
}

static bool parse_crs_value(const uint8_t *data, uint32_t limit, uint32_t pos,
                            uint32_t *gsi, bool *active_low,
                            bool *level_triggered)
{
    uint32_t length;
    uint32_t consumed;
    uint32_t end;
    uint32_t cursor;
    uint64_t size;
    char name[5];
    bool is_name;

    if (data[pos] != AML_BUFFER_OP) {
        return false;
    }
    if (!aml_pkg_length(data + pos + 1u, limit - pos - 1u, &length,
                        &consumed)) {
        return false;
    }
    end = pos + 1u + length;
    if (end > limit) {
        return false;
    }
    cursor = pos + 1u + consumed;
    if (!aml_read_value(data, end, &cursor, &size, name, sizeof(name),
                        &is_name) ||
        is_name) {
        return false;
    }
    if (size > (uint64_t)(end - cursor)) {
        return false;
    }
    return parse_resource_template(data, cursor, cursor + (uint32_t)size, gsi,
                                   active_low, level_triggered);
}

static bool find_device_package(const uint8_t *data, uint32_t limit,
                                const char *name, uint32_t *body,
                                uint32_t *end)
{
    if (data == NULL || name == NULL || body == NULL || end == NULL) {
        return false;
    }

    for (uint32_t i = 0; i + 4u <= limit; i++) {
        uint32_t first;

        if (memcmp(data + i, name, 4u) != 0) {
            continue;
        }
        first = i > 8u ? i - 8u : 0u;
        for (uint32_t j = first; j + 2u < i; j++) {
            uint32_t length;
            uint32_t consumed;
            uint32_t name_start;
            uint32_t package_end;

            if (data[j] != 0x5Bu || data[j + 1u] != 0x82u) {
                continue;
            }
            if (!aml_pkg_length(data + j + 2u, limit - j - 2u, &length,
                                &consumed)) {
                continue;
            }
            name_start = j + 2u + consumed;
            package_end = j + 2u + length;
            if (name_start == i && package_end <= limit) {
                *body = i;
                *end = package_end;
                return true;
            }
        }
    }
    return false;
}

static bool resolve_gsi_link(const uint8_t *data, uint32_t limit,
                             const char *name, uint32_t *gsi,
                             bool *active_low, bool *level_triggered)
{
    uint32_t body;
    uint32_t end;

    if (find_device_package(data, limit, name, &body, &end)) {
        for (uint32_t pos = body; pos + 4u <= end; pos++) {
            if (memcmp(data + pos, "_CRS", 4u) == 0 &&
                pos + 4u < end && data[pos + 4u] == AML_BUFFER_OP) {
                if (parse_crs_value(data, end, pos + 4u, gsi, active_low,
                                    level_triggered)) {
                    return true;
                }
            }
        }
        for (uint32_t pos = body; pos + 4u <= end; pos++) {
            if (memcmp(data + pos, "_UID", 4u) == 0) {
                uint64_t value;
                uint32_t cursor = pos + 4u;
                char uid_name[5];
                bool is_name;

                if (aml_read_value(data, end, &cursor, &value, uid_name,
                                   sizeof(uid_name), &is_name) &&
                    !is_name && value <= 0xFFu) {
                    *gsi = (uint32_t)value;
                    *active_low = false;
                    *level_triggered = true;
                    return true;
                }
            }
        }
    }

    if (name[0] == 'G' && name[1] == 'S' && name[2] == 'I' &&
        name[3] >= 'A' && name[3] <= 'H') {
        *gsi = 0x10u + (uint32_t)(name[3] - 'A');
        *active_low = false;
        *level_triggered = true;
        return true;
    }
    return false;
}

static bool parse_routing_package(const uint8_t *data, uint32_t limit,
                                  uint32_t package_pos)
{
    uint32_t length;
    uint32_t consumed;
    uint32_t end;
    uint32_t pos;
    uint8_t count;

    if (package_pos >= limit || data[package_pos] != AML_PACKAGE_OP) {
        return false;
    }
    if (!aml_pkg_length(data + package_pos + 1u, limit - package_pos - 1u,
                        &length, &consumed)) {
        return false;
    }
    end = package_pos + 1u + length;
    if (end > limit) {
        return false;
    }
    pos = package_pos + 1u + consumed;
    if (pos >= end) {
        return false;
    }
    count = data[pos++];

    for (uint32_t i = 0; i < count && pos < end; i++) {
        uint32_t entry_length;
        uint32_t entry_consumed;
        uint32_t entry_end;
        uint32_t value_pos;
        uint8_t value_count;
        uint64_t address;
        uint64_t pin;
        uint64_t source_index;
        uint64_t source_value;
        char source_name[5];
        char scratch[5];
        bool source_is_name;
        bool scratch_is_name;
        uint32_t gsi;
        bool active_low;
        bool level_triggered;

        if (data[pos] != AML_PACKAGE_OP) {
            return false;
        }
        if (!aml_pkg_length(data + pos + 1u, end - pos - 1u, &entry_length,
                            &entry_consumed)) {
            return false;
        }
        entry_end = pos + 1u + entry_length;
        if (entry_end > end) {
            return false;
        }
        value_pos = pos + 1u + entry_consumed;
        if (value_pos >= entry_end) {
            pos = entry_end;
            continue;
        }
        value_count = data[value_pos++];
        if (value_count < 4u) {
            pos = entry_end;
            continue;
        }

        if (!aml_read_value(data, entry_end, &value_pos, &address, scratch,
                            sizeof(scratch), &scratch_is_name) ||
            scratch_is_name) {
            pos = entry_end;
            continue;
        }
        if (!aml_read_value(data, entry_end, &value_pos, &pin, scratch,
                            sizeof(scratch), &scratch_is_name) ||
            scratch_is_name || pin > 3u) {
            pos = entry_end;
            continue;
        }
        if (!aml_read_value(data, entry_end, &value_pos, &source_value,
                            source_name, sizeof(source_name),
                            &source_is_name)) {
            pos = entry_end;
            continue;
        }
        if (!aml_read_value(data, entry_end, &value_pos, &source_index,
                            scratch, sizeof(scratch), &scratch_is_name) ||
            scratch_is_name) {
            pos = entry_end;
            continue;
        }

        if (source_is_name) {
            if (!resolve_gsi_link(data, limit, source_name, &gsi, &active_low,
                                  &level_triggered)) {
                pos = entry_end;
                continue;
            }
        } else {
            if (source_value != 0u) {
                pos = entry_end;
                continue;
            }
            gsi = (uint32_t)source_index;
            active_low = true;
            level_triggered = true;
        }

        if (route_count < ACPI_PCI_MAX_ROUTES) {
            struct acpi_pci_route *route = &routes[route_count++];

            memset(route, 0, sizeof(*route));
            route->address = (uint32_t)address;
            route->pin = (uint8_t)pin;
            route->gsi = gsi;
            route->active_low = active_low;
            route->level_triggered = level_triggered;
            if (source_is_name) {
                memcpy(route->source, source_name, 5u);
            }
        }

        pos = entry_end;
    }

    return true;
}

static bool find_named_package(const uint8_t *data, uint32_t limit,
                               const char *name, uint32_t *package_pos)
{
    for (uint32_t i = 0; i + 5u <= limit; i++) {
        if (memcmp(data + i, name, 4u) == 0 &&
            data[i + 4u] == AML_PACKAGE_OP) {
            *package_pos = i + 4u;
            return true;
        }
    }
    return false;
}

static bool parse_table(const struct acpi_table_header *header)
{
    const uint8_t *data = (const uint8_t *)header;
    uint32_t limit;
    uint32_t package_pos;

    if (header == NULL || header->length < ACPI_TABLE_HEADER_LENGTH ||
        header->length > ACPI_MAX_TABLE_LENGTH) {
        return false;
    }
    limit = header->length;
    if (find_named_package(data, limit, "PRTA", &package_pos) ||
        find_named_package(data, limit, "_PRT", &package_pos)) {
        return parse_routing_package(data, limit, package_pos);
    }
    return false;
}

bool acpi_pci_routing_init(void)
{
    const struct acpi_table_ref *fadt;
    const struct acpi_info *info;
    uint64_t dsdt_physical;
    const struct acpi_table_header *dsdt;

    if (initialized) {
        return route_count != 0;
    }
    initialized = true;
    route_count = 0;

    fadt = acpi_find_table("FACP");
    if (fadt == NULL || fadt->header == NULL ||
        fadt->header->length < 0x30u) {
        pr_warn("acpi: PCI routing unavailable without a usable FADT");
        return false;
    }

    dsdt_physical = read_u32(fadt->header, 40u);
    if (dsdt_physical == 0 && fadt->header->length >= 148u) {
        dsdt_physical = read_u64(fadt->header, 140u);
    }
    if (dsdt_physical != 0) {
        dsdt = paging_phys_to_virt(dsdt_physical);
        if (dsdt != NULL && memcmp(dsdt->signature, "DSDT", 4u) == 0) {
            (void)parse_table(dsdt);
        }
    }

    info = acpi_get_info();
    for (uint32_t i = 0; i < info->table_count; i++) {
        if (memcmp(info->tables[i].signature, "SSDT", 4u) == 0 &&
            info->tables[i].header != NULL) {
            (void)parse_table(info->tables[i].header);
        }
    }

    if (route_count == 0) {
        pr_warn("acpi: no PCI routing entries found");
        return false;
    }
    pr_info("acpi: PCI routing entries=%u", (unsigned int)route_count);
    return true;
}

uint32_t acpi_pci_route_count(void)
{
    return route_count;
}

bool acpi_pci_route_lookup(uint8_t slot, uint8_t pin, uint32_t *gsi,
                           bool *active_low, bool *level_triggered)
{
    if (gsi == NULL || active_low == NULL || level_triggered == NULL ||
        pin > 3u) {
        return false;
    }

    for (uint32_t i = 0; i < route_count; i++) {
        uint32_t address = routes[i].address;
        uint16_t function = (uint16_t)(address & 0xFFFFu);

        if (((address >> 16) & 0xFFu) != slot || routes[i].pin != pin) {
            continue;
        }
        if (function != 0xFFFFu && function != 0u) {
            continue;
        }
        *gsi = routes[i].gsi;
        *active_low = routes[i].active_low;
        *level_triggered = routes[i].level_triggered;
        return true;
    }
    return false;
}
