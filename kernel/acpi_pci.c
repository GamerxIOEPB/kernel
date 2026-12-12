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
#define AML_NAME_OP    0x08u
#define AML_SCOPE_OP   0x10u
#define AML_METHOD_OP  0x14u
#define AML_DEVICE_OP  0x82u
#define AML_PROCESSOR_OP 0x83u
#define AML_POWER_RES_OP 0x84u
#define AML_THERMAL_ZONE_OP 0x85u

#define AML_MAX_DEVICES 64u
#define AML_MAX_DEPTH 8u

#define AML_EISA_PNP0A03 0x030AD041u
#define AML_EISA_PNP0A08 0x080AD041u

struct aml_device {
    bool used;
    int parent;
    uint8_t depth;
    uint32_t scope_start;
    uint32_t body;
    uint32_t end;
    uint32_t hid[2];
    uint32_t cid[2];
    uint8_t hid_count;
    uint8_t cid_count;
    bool has_bbn;
    uint64_t bbn;
    uint32_t prt_pos[2];
    uint8_t prt_count;
    uint32_t alt_prt_pos[4];
    uint8_t alt_prt_count;
    bool is_root;
    bool bus_known;
    uint8_t bus;
    char name[5];
};

static struct acpi_pci_route routes[ACPI_PCI_MAX_ROUTES];
static uint32_t route_count;
static uint32_t bridge_route_count;
static bool initialized;

static struct aml_device devices[AML_MAX_DEVICES];
static uint32_t device_count;

struct acpi_pci_snapshot {
    struct acpi_pci_route routes[ACPI_PCI_MAX_ROUTES];
    uint32_t route_count;
    uint32_t bridge_route_count;
    bool saved;
};

static struct acpi_pci_snapshot live_snapshot;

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

static bool aml_package_at(const uint8_t *data, uint32_t limit,
                           uint32_t op, uint32_t op_size, uint32_t *body,
                           uint32_t *end)
{
    uint32_t length;
    uint32_t consumed;
    uint64_t package_end;

    if (data == NULL || body == NULL || end == NULL ||
        op + op_size > limit) {
        return false;
    }
    if (!aml_pkg_length(data + op + op_size, limit - op - op_size, &length,
                        &consumed)) {
        return false;
    }
    package_end = (uint64_t)op + op_size + length;
    if (package_end > limit || op + op_size + consumed > package_end) {
        return false;
    }
    *body = op + op_size + consumed;
    *end = (uint32_t)package_end;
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
        uint32_t body;
        uint32_t end;

        if (!aml_package_at(data, limit, *pos, 1u, &body, &end)) {
            return false;
        }
        (void)body;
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
    uint32_t body;
    uint32_t end;
    uint32_t cursor;
    uint64_t size;
    char name[5];
    bool is_name;

    if (pos >= limit || data[pos] != AML_BUFFER_OP) {
        return false;
    }
    if (!aml_package_at(data, limit, pos, 1u, &body, &end)) {
        return false;
    }
    cursor = body;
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
            uint32_t package_body;
            uint32_t package_end;
            uint32_t cursor;
            uint32_t name_start;
            char segment[5];

            if (data[j] != 0x5Bu || data[j + 1u] != AML_DEVICE_OP) {
                continue;
            }
            if (!aml_package_at(data, limit, j, 2u, &package_body,
                                &package_end)) {
                continue;
            }
            cursor = package_body;
            name_start = cursor;
            if (!aml_read_name(data, package_end, &cursor, segment,
                               sizeof(segment))) {
                continue;
            }
            if (name_start == i && package_end <= limit) {
                *body = i;
                *end = package_end;
                return true;
            }
        }
    }
    return false;
}

static bool resolve_gsi_link_range(const uint8_t *data, uint32_t start,
                                   uint32_t end, const char *name,
                                   uint32_t *gsi, bool *active_low,
                                   bool *level_triggered)
{
    uint32_t body;
    uint32_t package_end;

    if (start >= end || end > start + (1024u * 1024u)) {
        return false;
    }
    if (find_device_package(data + start, end - start, name, &body,
                            &package_end)) {
        for (uint32_t pos = body; pos + 4u <= package_end; pos++) {
            if (memcmp(data + start + pos, "_CRS", 4u) == 0 &&
                pos + 4u < package_end &&
                data[start + pos + 4u] == AML_BUFFER_OP) {
                if (parse_crs_value(data + start, package_end,
                                    pos + 4u, gsi, active_low,
                                    level_triggered)) {
                    return true;
                }
            }
        }
        for (uint32_t pos = body; pos + 4u <= package_end; pos++) {
            if (memcmp(data + start + pos, "_UID", 4u) == 0) {
                uint64_t value;
                uint32_t cursor = pos + 4u;
                char uid_name[5];
                bool is_name;

                if (aml_read_value(data + start, package_end, &cursor, &value,
                                   uid_name, sizeof(uid_name), &is_name) &&
                    !is_name && value <= 0xFFu) {
                    *gsi = (uint32_t)value;
                    *active_low = false;
                    *level_triggered = true;
                    return true;
                }
            }
        }
    }
    return false;
}

static bool resolve_gsi_link(const uint8_t *data, uint32_t limit,
                             const char *name, uint32_t *gsi,
                             bool *active_low, bool *level_triggered)
{
    if (resolve_gsi_link_range(data, 0, limit, name, gsi, active_low,
                               level_triggered)) {
        return true;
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

static void add_route(uint32_t address, uint8_t bus, uint8_t pin,
                      uint32_t gsi, bool active_low, bool level_triggered,
                      enum acpi_pci_route_source source,
                      const char *source_name, const char *bridge)
{
    struct acpi_pci_route *route;

    if (route_count >= ACPI_PCI_MAX_ROUTES) {
        return;
    }
    route = &routes[route_count++];
    memset(route, 0, sizeof(*route));
    route->address = address;
    route->bus = bus;
    route->pin = pin;
    route->gsi = gsi;
    route->active_low = active_low;
    route->level_triggered = level_triggered;
    route->source = source;
    if (source_name != NULL) {
        memcpy(route->source_name, source_name, 4u);
        route->source_name[4] = '\0';
    }
    if (bridge != NULL) {
        memcpy(route->bridge, bridge, 4u);
        route->bridge[4] = '\0';
    }
    if (source == ACPI_PCI_ROUTE_BRIDGE) {
        bridge_route_count++;
    }
}

static bool parse_routing_package(const uint8_t *data, uint32_t limit,
                                  uint32_t package_pos, uint8_t bus,
                                  enum acpi_pci_route_source source,
                                  const char *bridge, uint32_t scope_start,
                                  uint32_t scope_end)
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
            bool resolved = false;

            if (scope_end > scope_start) {
                resolved = resolve_gsi_link_range(data, scope_start, scope_end,
                                                  source_name, &gsi,
                                                  &active_low,
                                                  &level_triggered);
            }
            if (!resolved) {
                resolved = resolve_gsi_link(data, limit, source_name, &gsi,
                                            &active_low, &level_triggered);
            }
            if (!resolved) {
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

        add_route((uint32_t)address, bus, (uint8_t)pin, gsi, active_low,
                  level_triggered, source,
                  source_is_name ? source_name : NULL, bridge);
        pos = entry_end;
    }

    return true;
}

static int aml_add_device(int parent, const char *name, uint32_t scope_start,
                          uint32_t body, uint32_t end, uint8_t depth)
{
    struct aml_device *device;

    if (device_count >= AML_MAX_DEVICES || depth > AML_MAX_DEPTH) {
        return -1;
    }
    device = &devices[device_count];
    memset(device, 0, sizeof(*device));
    device->used = true;
    device->parent = parent;
    device->scope_start = scope_start;
    device->body = body;
    device->end = end;
    device->depth = depth;
    memcpy(device->name, name, 5u);
    return (int)device_count++;
}

static void aml_scan_names(const uint8_t *data, uint32_t limit,
                           uint32_t start, uint32_t end, int owner,
                           uint8_t depth)
{
    uint32_t pos = start;
    struct aml_device *device = owner >= 0 ? &devices[owner] : NULL;

    if (depth > AML_MAX_DEPTH || device == NULL) {
        return;
    }
    while (pos < end) {
        if (data[pos] == 0x5Bu && pos + 1u < end) {
            if (data[pos + 1u] == AML_DEVICE_OP ||
                data[pos + 1u] == AML_PROCESSOR_OP ||
                data[pos + 1u] == AML_POWER_RES_OP ||
                data[pos + 1u] == AML_THERMAL_ZONE_OP) {
                uint32_t body;
                uint32_t package_end;

                if (aml_package_at(data, end, pos, 2u, &body,
                                   &package_end)) {
                    if (data[pos + 1u] == AML_DEVICE_OP) {
                        pos = package_end;
                        continue;
                    }
                    pos = package_end;
                    continue;
                }
            }
        }
        if (data[pos] == AML_SCOPE_OP) {
            uint32_t body;
            uint32_t package_end;

            if (aml_package_at(data, end, pos, 1u, &body, &package_end)) {
                aml_scan_names(data, limit, body, package_end, owner,
                               (uint8_t)(depth + 1u));
                pos = package_end;
                continue;
            }
        }
        if (data[pos] == AML_METHOD_OP) {
            uint32_t body;
            uint32_t package_end;

            if (aml_package_at(data, end, pos, 1u, &body, &package_end)) {
                (void)body;
                pos = package_end;
                continue;
            }
        }
        if (data[pos] == AML_NAME_OP) {
            uint32_t name_pos = pos + 1u;
            char name[5];

            if (!aml_read_name(data, end, &name_pos, name, sizeof(name))) {
                pos++;
                continue;
            }
            if (memcmp(name, "_PRT", 4u) == 0) {
                if (device->prt_count < 2u) {
                    device->prt_pos[device->prt_count++] = name_pos;
                }
            } else if (name[0] == 'P' && name[1] == 'R' &&
                       name[2] == 'T' && name[3] >= 'A' &&
                       name[3] <= 'D') {
                if (device->alt_prt_count < 4u) {
                    device->alt_prt_pos[device->alt_prt_count++] = name_pos;
                }
            }
            {
                uint64_t value;
                char reference[5];
                bool is_name;
                uint32_t next = name_pos;

                if (!aml_read_value(data, end, &next, &value, reference,
                                    sizeof(reference), &is_name)) {
                    pos = name_pos;
                    continue;
                }
                if (!is_name) {
                    if (memcmp(name, "_HID", 4u) == 0 ||
                        memcmp(name, "_CID", 4u) == 0) {
                        uint32_t *list;
                        uint8_t count;
                        uint8_t capacity;

                        if (memcmp(name, "_HID", 4u) == 0) {
                            list = device->hid;
                            count = device->hid_count;
                            capacity = 2u;
                        } else {
                            list = device->cid;
                            count = device->cid_count;
                            capacity = 2u;
                        }
                        if (count < capacity && value <= UINT32_MAX) {
                            list[count++] = (uint32_t)value;
                            if (memcmp(name, "_HID", 4u) == 0) {
                                device->hid_count = count;
                            } else {
                                device->cid_count = count;
                            }
                        }
                    } else if (memcmp(name, "_BBN", 4u) == 0 &&
                               value <= 0xFFu) {
                        device->has_bbn = true;
                        device->bbn = value;
                    }
                }
                pos = next;
                continue;
            }
        }
        if (data[pos] == AML_PACKAGE_OP || data[pos] == AML_BUFFER_OP) {
            uint32_t body;
            uint32_t package_end;

            if (aml_package_at(data, end, pos, 1u, &body, &package_end)) {
                (void)body;
                pos = package_end;
                continue;
            }
        }
        pos++;
    }
}

static void aml_scan_scope(const uint8_t *data, uint32_t limit,
                           uint32_t start, uint32_t end, int parent,
                           uint8_t depth)
{
    uint32_t pos = start;

    if (depth > AML_MAX_DEPTH) {
        return;
    }
    while (pos < end) {
        if (data[pos] == 0x5Bu && pos + 1u < end &&
            data[pos + 1u] == AML_DEVICE_OP) {
            uint32_t body;
            uint32_t package_end;
            uint32_t name_pos;
            char name[5];

            if (!aml_package_at(data, end, pos, 2u, &body, &package_end)) {
                pos++;
                continue;
            }
            name_pos = body;
            if (!aml_read_name(data, package_end, &name_pos, name,
                               sizeof(name))) {
                pos = package_end;
                continue;
            }
            {
                int index = aml_add_device(parent, name, pos, name_pos,
                                           package_end, depth);

                if (index >= 0) {
                    aml_scan_names(data, limit, name_pos, package_end, index,
                                   (uint8_t)(depth + 1u));
                    aml_scan_scope(data, limit, name_pos, package_end, index,
                                   (uint8_t)(depth + 1u));
                }
            }
            pos = package_end;
            continue;
        }
        if (data[pos] == AML_SCOPE_OP) {
            uint32_t body;
            uint32_t package_end;
            uint32_t name_pos;
            char name[5];

            if (!aml_package_at(data, end, pos, 1u, &body, &package_end)) {
                pos++;
                continue;
            }
            name_pos = body;
            if (!aml_read_name(data, package_end, &name_pos, name,
                               sizeof(name))) {
                pos = package_end;
                continue;
            }
            aml_scan_names(data, limit, name_pos, package_end, parent,
                           (uint8_t)(depth + 1u));
            aml_scan_scope(data, limit, name_pos, package_end, parent,
                           (uint8_t)(depth + 1u));
            pos = package_end;
            continue;
        }
        if (data[pos] == AML_METHOD_OP ||
            (data[pos] == 0x5Bu && pos + 1u < end &&
             (data[pos + 1u] == AML_PROCESSOR_OP ||
              data[pos + 1u] == AML_POWER_RES_OP ||
              data[pos + 1u] == AML_THERMAL_ZONE_OP))) {
            uint32_t body;
            uint32_t package_end;
            uint32_t op_size = data[pos] == AML_METHOD_OP ? 1u : 2u;

            if (aml_package_at(data, end, pos, op_size, &body,
                               &package_end)) {
                (void)body;
                pos = package_end;
                continue;
            }
        }
        if (data[pos] == AML_NAME_OP) {
            uint32_t name_pos = pos + 1u;
            char name[5];
            uint64_t value;
            char reference[5];
            bool is_name;
            uint32_t next;

            if (!aml_read_name(data, end, &name_pos, name, sizeof(name))) {
                pos++;
                continue;
            }
            next = name_pos;
            if (!aml_read_value(data, end, &next, &value, reference,
                                sizeof(reference), &is_name)) {
                pos = name_pos;
                continue;
            }
            pos = next;
            continue;
        }
        if (data[pos] == AML_PACKAGE_OP || data[pos] == AML_BUFFER_OP) {
            uint32_t body;
            uint32_t package_end;

            if (aml_package_at(data, end, pos, 1u, &body, &package_end)) {
                (void)body;
                pos = package_end;
                continue;
            }
        }
        pos++;
    }
}

static bool aml_eisa_is_root(uint32_t value)
{
    return value == AML_EISA_PNP0A03 || value == AML_EISA_PNP0A08;
}

static bool device_is_root(const struct aml_device *device)
{
    for (uint8_t i = 0; i < device->hid_count; i++) {
        if (aml_eisa_is_root(device->hid[i])) {
            return true;
        }
    }
    for (uint8_t i = 0; i < device->cid_count; i++) {
        if (aml_eisa_is_root(device->cid[i])) {
            return true;
        }
    }
    return false;
}

static void parse_aml_body(const uint8_t *data, uint32_t limit)
{
    memset(devices, 0, sizeof(devices));
    device_count = 0;
    aml_scan_scope(data, limit, 0, limit, -1, 0);

    for (uint32_t i = 0; i < device_count; i++) {
        struct aml_device *device = &devices[i];

        device->is_root = device_is_root(device);
        if (device->has_bbn) {
            device->bus_known = true;
            device->bus = (uint8_t)device->bbn;
        }
        if (device->is_root) {
            device->bus_known = true;
            device->bus = 0;
        }
        if (device->prt_count == 0 && device->alt_prt_count == 0) {
            continue;
        }
        if (!device->bus_known && device->is_root) {
            device->bus_known = true;
            device->bus = 0;
        }
        if (!device->bus_known) {
            continue;
        }
        if (!device->is_root && device->bus == 0 &&
            (device->prt_count != 0 || device->alt_prt_count != 0)) {
            device->is_root = true;
        }
    }

    for (uint32_t i = 0; i < device_count; i++) {
        struct aml_device *device = &devices[i];
        enum acpi_pci_route_source source;
        uint32_t *positions;
        uint8_t count;

        if (!device->bus_known) {
            continue;
        }
        if (device->prt_count != 0) {
            positions = device->prt_pos;
            count = device->prt_count;
        } else {
            positions = device->alt_prt_pos;
            count = device->alt_prt_count;
        }
        if (count == 0) {
            continue;
        }
        source = device->is_root || device->bus == 0
                     ? ACPI_PCI_ROUTE_ROOT
                     : ACPI_PCI_ROUTE_BRIDGE;
        for (uint8_t route_index = 0; route_index < count; route_index++) {
            (void)parse_routing_package(data, limit,
                                        positions[route_index],
                                        device->bus, source, device->name,
                                        device->body, device->end);
        }
    }
}

static bool find_named_package(const uint8_t *data, uint32_t limit,
                               const char *name, uint32_t *package_pos);

static bool parse_table(const struct acpi_table_header *header)
{
    const uint8_t *data = (const uint8_t *)header;
    uint32_t limit;
    uint32_t before;

    if (header == NULL || header->length < ACPI_TABLE_HEADER_LENGTH ||
        header->length > ACPI_MAX_TABLE_LENGTH) {
        return false;
    }
    limit = header->length;
    before = route_count;
    if (limit > ACPI_TABLE_HEADER_LENGTH) {
        parse_aml_body(data + ACPI_TABLE_HEADER_LENGTH,
                       limit - ACPI_TABLE_HEADER_LENGTH);
    }
    if (route_count == before) {
        uint32_t package_pos;

        if (find_named_package(data, limit, "PRTA", &package_pos) ||
            find_named_package(data, limit, "_PRT", &package_pos)) {
            (void)parse_routing_package(data, limit, package_pos, 0,
                                        ACPI_PCI_ROUTE_ROOT, NULL,
                                        ACPI_TABLE_HEADER_LENGTH, limit);
        }
    }
    return route_count != before;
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
    bridge_route_count = 0;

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
    pr_info("acpi: PCI routing entries=%u bridge=%u root=%u",
            (unsigned int)route_count,
            (unsigned int)bridge_route_count,
            (unsigned int)(route_count - bridge_route_count));
    return true;
}

uint32_t acpi_pci_route_count(void)
{
    return route_count;
}

uint32_t acpi_pci_bridge_route_count(void)
{
    return bridge_route_count;
}

static const char *acpi_pci_source_name(enum acpi_pci_route_source source)
{
    switch (source) {
    case ACPI_PCI_ROUTE_BRIDGE:
        return "bridge";
    case ACPI_PCI_ROUTE_ROOT:
        return "root";
    case ACPI_PCI_ROUTE_SWIZZLE:
        return "swizzle";
    case ACPI_PCI_ROUTE_NONE:
    default:
        return "none";
    }
}

void acpi_pci_report_routes(void)
{
    for (uint32_t i = 0; i < route_count; i++) {
        const struct acpi_pci_route *route = &routes[i];
        uint16_t function = (uint16_t)(route->address & 0xFFFFu);

        pr_info("acpi: prt bus=%u slot=%u function=0x%x pin=%c gsi=%u source=%s link=%s bridge=%s",
                (unsigned int)route->bus,
                (unsigned int)((route->address >> 16) & 0xFFu),
                (unsigned int)function,
                (char)('A' + (route->pin & 3u)),
                (unsigned int)route->gsi,
                acpi_pci_source_name(route->source),
                route->source_name,
                route->bridge);
    }
}

bool acpi_pci_route_lookup_bus(uint8_t bus, uint8_t slot, uint8_t function,
                               uint8_t pin,
                               struct acpi_pci_route_info *info)
{
    if (info == NULL || pin > 3u) {
        return false;
    }

    for (uint32_t i = 0; i < route_count; i++) {
        uint32_t address = routes[i].address;
        uint16_t route_function = (uint16_t)(address & 0xFFFFu);

        if (routes[i].bus != bus ||
            ((address >> 16) & 0xFFu) != slot ||
            routes[i].pin != pin) {
            continue;
        }
        if (route_function != 0xFFFFu && route_function != function) {
            continue;
        }
        memset(info, 0, sizeof(*info));
        info->gsi = routes[i].gsi;
        info->active_low = routes[i].active_low;
        info->level_triggered = routes[i].level_triggered;
        info->source = routes[i].source;
        info->bus = routes[i].bus;
        info->slot = slot;
        info->function = function;
        info->pin = pin;
        memcpy(info->source_name, routes[i].source_name, 5u);
        memcpy(info->bridge, routes[i].bridge, 5u);
        return true;
    }
    return false;
}

bool acpi_pci_route_lookup_root(uint8_t slot, uint8_t function, uint8_t pin,
                                struct acpi_pci_route_info *info)
{
    return acpi_pci_route_lookup_bus(0, slot, function, pin, info);
}

bool acpi_pci_route_lookup(uint8_t slot, uint8_t pin, uint32_t *gsi,
                           bool *active_low, bool *level_triggered)
{
    struct acpi_pci_route_info info;

    if (gsi == NULL || active_low == NULL || level_triggered == NULL ||
        pin > 3u) {
        return false;
    }
    if (!acpi_pci_route_lookup_bus(0, slot, 0, pin, &info)) {
        return false;
    }
    *gsi = info.gsi;
    *active_low = info.active_low;
    *level_triggered = info.level_triggered;
    return true;
}

uint32_t acpi_pci_swizzle_gsi(uint8_t pin, uint8_t slot, uint8_t irq_line)
{
    (void)slot;
    if (irq_line != 0u && irq_line != 0xFFu) {
        return irq_line;
    }
    return 0x10u + (uint32_t)(pin & 3u);
}

bool acpi_pci_load_test_aml(const uint8_t *data, uint32_t length)
{
    if (data == NULL || length == 0 || length > ACPI_MAX_TABLE_LENGTH) {
        return false;
    }
    if (!live_snapshot.saved) {
        memcpy(live_snapshot.routes, routes, sizeof(routes));
        live_snapshot.route_count = route_count;
        live_snapshot.bridge_route_count = bridge_route_count;
        live_snapshot.saved = true;
    }
    route_count = 0;
    bridge_route_count = 0;
    parse_aml_body(data, length);
    return route_count != 0;
}

void acpi_pci_restore_live(void)
{
    if (!live_snapshot.saved) {
        return;
    }
    memcpy(routes, live_snapshot.routes, sizeof(routes));
    route_count = live_snapshot.route_count;
    bridge_route_count = live_snapshot.bridge_route_count;
    live_snapshot.saved = false;
}
