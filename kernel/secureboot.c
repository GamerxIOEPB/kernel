#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>
#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/cpu.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/secureboot.h>
#include <kernel/string.h>

#define EFI_SYSTEM_TABLE_SIGNATURE 0x5453595320494249ull /* "IBI SYST" */
#define EFI_SYSTEM_TABLE_RUNTIME_SERVICES_OFFSET 0x58u
#define EFI_RUNTIME_GET_VARIABLE_OFFSET 0x48u
#define EFI_VARIABLE_NV_BS_RT 0x00000007u
#define EFI_SUCCESS 0ull
#define EFI_UNSUPPORTED 0x8000000000000003ull
#define EFI_NOT_FOUND 0x800000000000000Eull
#define SECUREBOOT_TOKEN_PREFIX "secureboot="
#define SECUREBOOT_TOKEN_PREFIX_LENGTH 11u

struct efi_guid {
    uint32_t data1;
    uint16_t data2;
    uint16_t data3;
    uint8_t data4[8];
};

struct efi_table_header {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t crc32;
    uint32_t reserved;
};

typedef uint64_t (__attribute__((ms_abi)) *efi_get_variable_fn)(
    uint16_t *name, struct efi_guid *guid, uint32_t *attributes,
    uint64_t *data_size, void *data);

static const struct efi_guid efi_global_variable_guid = {
    .data1 = 0x8be4df61u,
    .data2 = 0x93cau,
    .data3 = 0x11d2u,
    .data4 = {0xaau, 0x0du, 0x00u, 0xe0u, 0x98u, 0x03u, 0x2bu, 0x8cu},
};

static const uint16_t secureboot_variable[] = {
    'S', 'e', 'c', 'u', 'r', 'e', 'B', 'o', 'o', 't', 0u,
};
static const uint16_t setup_mode_variable[] = {
    'S', 'e', 't', 'u', 'p', 'M', 'o', 'd', 'e', 0u,
};
static const uint16_t audit_mode_variable[] = {
    'A', 'u', 'd', 'i', 't', 'M', 'o', 'd', 'e', 0u,
};
static const uint16_t deployed_mode_variable[] = {
    'D', 'e', 'p', 'l', 'o', 'y', 'e', 'd', 'M', 'o', 'd', 'e', 0u,
};

static struct secureboot_stats statistics;
static enum secureboot_state observed_state;
static enum secureboot_policy boot_policy = SECUREBOOT_POLICY_DETECT;
static bool boot_policy_present;
static bool probed;

#define CR4_LA57 (1ull << 12)
#define EFI_IDENTITY_GIB 4u
#define EFI_IDENTITY_PD_COUNT (EFI_IDENTITY_GIB)
#define EFI_TABLE_ADDRESS_MASK 0x000FFFFFFFFFF000ull

/*
 * Firmware runtime services continue to run with the firmware's identity
 * assumptions after ExitBootServices(): OVMF calls through function pointers
 * and accesses data structures using physical addresses. Limine installs its
 * own page tables (kernel high half plus HHDM) before entering the kernel, so
 * those low physical addresses are not executable or addressable. Entering a
 * temporary identity map for the low 4 GiB makes the runtime call work without
 * disturbing the kernel's high-half mappings, which are copied from the live
 * root table.
 */
static uint64_t identity_pml4[512] __attribute__((aligned(KERNEL_PAGE_SIZE)));
static uint64_t identity_pdpt[512] __attribute__((aligned(KERNEL_PAGE_SIZE)));
static uint64_t identity_pd[EFI_IDENTITY_PD_COUNT][512]
    __attribute__((aligned(KERNEL_PAGE_SIZE)));
static uint64_t identity_root;
static bool identity_ready;

static bool secureboot_is_uefi(void)
{
    return boot_firmware_type() == LIMINE_FIRMWARE_TYPE_EFI64 ||
           boot_firmware_type() == LIMINE_FIRMWARE_TYPE_EFI32;
}

static uint64_t secureboot_efi_physical(uint64_t address)
{
    uint64_t hhdm = boot_hhdm_offset();

    if (hhdm != 0u && address >= hhdm) {
        return address - hhdm;
    }
    return address;
}

static uint64_t secureboot_efi_virtual(uint64_t address)
{
    return boot_hhdm_offset() + secureboot_efi_physical(address);
}

static uint64_t secureboot_table_physical(const void *table)
{
    uint64_t virtual_address = (uint64_t)(uintptr_t)table;
    uint64_t kernel_virtual = boot_kernel_virtual_base();
    uint64_t kernel_physical = boot_kernel_physical_base();

    if (kernel_virtual == 0u || virtual_address < kernel_virtual) {
        return 0u;
    }
    return kernel_physical + (virtual_address - kernel_virtual);
}

static bool secureboot_identity_prepare(void)
{
    const uint64_t *current_root;
    uint64_t current_root_physical;
    uint64_t hhdm;
    uint64_t pdpt_physical;
    unsigned int gigabyte;
    unsigned int entry;

    if (identity_ready) {
        return true;
    }
    if ((cpu_read_cr4() & CR4_LA57) != 0u) {
        return false;
    }
    hhdm = boot_hhdm_offset();
    if (hhdm == 0u) {
        return false;
    }

    current_root_physical = cpu_read_cr3() & EFI_TABLE_ADDRESS_MASK;
    current_root = (const uint64_t *)(uintptr_t)(hhdm +
                                                 current_root_physical);
    memset(identity_pml4, 0, sizeof(identity_pml4));
    memset(identity_pdpt, 0, sizeof(identity_pdpt));
    memset(identity_pd, 0, sizeof(identity_pd));

    /*
     * Keep every high-half entry (kernel image, stacks, per-CPU data, HHDM)
     * so the C code around the firmware call stays mapped. Only the low half
     * is replaced by the identity map.
     */
    for (entry = 256u; entry < 512u; entry++) {
        identity_pml4[entry] = current_root[entry];
    }

    pdpt_physical = secureboot_table_physical(identity_pdpt);
    if (pdpt_physical == 0u) {
        return false;
    }
    for (gigabyte = 0u; gigabyte < EFI_IDENTITY_PD_COUNT; gigabyte++) {
        uint64_t pd_physical = secureboot_table_physical(
            identity_pd[gigabyte]);

        if (pd_physical == 0u) {
            return false;
        }
        identity_pdpt[gigabyte] = pd_physical |
                                  PAGE_PRESENT | PAGE_WRITE;
        for (entry = 0u; entry < 512u; entry++) {
            uint64_t physical = (uint64_t)gigabyte * 0x40000000ull +
                                (uint64_t)entry * KERNEL_TWO_MIB;

            identity_pd[gigabyte][entry] = physical |
                                           PAGE_PRESENT | PAGE_WRITE |
                                           PAGE_HUGE;
        }
    }
    identity_pml4[0] = pdpt_physical | PAGE_PRESENT | PAGE_WRITE;
    identity_root = secureboot_table_physical(identity_pml4);
    if (identity_root == 0u) {
        return false;
    }
    identity_ready = true;
    return true;
}

struct secureboot_firmware_state {
    uint64_t cr3;
    bool cet;
};

static struct secureboot_firmware_state secureboot_firmware_enter(void)
{
    struct secureboot_firmware_state saved;
    uint64_t cr4 = cpu_read_cr4();

    saved.cr3 = cpu_read_cr3();
    saved.cet = (cr4 & CR4_CET) != 0u;

    /*
     * IBT would fault on the first indirect branch into firmware code, which
     * is not compiled with ENDBR64. Runtime services are trusted firmware;
     * disable CET only for the duration of the call and restore it after.
     */
    if (saved.cet) {
        cpu_write_cr4(cr4 & ~CR4_CET);
    }
    cpu_write_cr3(identity_root);
    return saved;
}

static void secureboot_firmware_leave(struct secureboot_firmware_state saved)
{
    cpu_write_cr3(saved.cr3);
    if (saved.cet) {
        cpu_write_cr4(cpu_read_cr4() | CR4_CET);
    }
}

static uint64_t secureboot_read_u8(efi_get_variable_fn get_variable,
                                   const uint16_t *name, uint8_t *value)
{
    uint8_t data[8] = {0};
    uint64_t data_size = sizeof(data);
    uint32_t attributes = 0;
    uint64_t status;

    status = get_variable((uint16_t *)(uintptr_t)name,
                          (struct efi_guid *)(uintptr_t)
                              &efi_global_variable_guid,
                          &attributes, &data_size, data);
    statistics.variable_reads++;
    if (status != EFI_SUCCESS) {
        statistics.variable_failures++;
        return status;
    }
    if (data_size < 1u ||
        (attributes & EFI_VARIABLE_NV_BS_RT) == 0u) {
        statistics.variable_failures++;
        return 0x8000000000000002ull; /* EFI_DEVICE_ERROR */
    }
    *value = data[0];
    return EFI_SUCCESS;
}

void secureboot_probe(void)
{
    uint8_t secure_boot = 0;
    uint8_t setup_mode = 0;
    uint8_t audit_mode = 0;
    uint8_t deployed_mode = 0;
    efi_get_variable_fn get_variable;
    const struct efi_table_header *system_table;
    uint64_t system_table_address;
    uint64_t runtime_services;
    uint64_t get_variable_address;
    uint64_t secure_boot_status;
    uint64_t setup_mode_status;
    bool secure_boot_ok;
    bool setup_mode_ok;

    if (probed) {
        return;
    }
    probed = true;
    statistics.probes = 1u;
    observed_state = SECUREBOOT_UNSUPPORTED;

    if (!secureboot_is_uefi() || !boot_efi_system_table_available()) {
        return;
    }

    system_table_address =
        secureboot_efi_virtual(boot_efi_system_table_address());
    if (system_table_address == 0u) {
        return;
    }
    statistics.system_table = true;
    system_table = (const struct efi_table_header *)(uintptr_t)
        system_table_address;
    if (system_table->signature != EFI_SYSTEM_TABLE_SIGNATURE) {
        observed_state = SECUREBOOT_ERROR;
        return;
    }

    runtime_services =
        *(const uint64_t *)(uintptr_t)(system_table_address +
                                       EFI_SYSTEM_TABLE_RUNTIME_SERVICES_OFFSET);
    if (runtime_services == 0u) {
        observed_state = SECUREBOOT_ERROR;
        return;
    }
    statistics.runtime_services = true;

    get_variable_address =
        *(const uint64_t *)(uintptr_t)(secureboot_efi_virtual(runtime_services) +
                                       EFI_RUNTIME_GET_VARIABLE_OFFSET);
    if (get_variable_address == 0u) {
        observed_state = SECUREBOOT_ERROR;
        return;
    }
    get_variable = (efi_get_variable_fn)(uintptr_t)
        secureboot_efi_physical(get_variable_address);

    /*
     * Firmware is not required to be reachable through Limine's page tables,
     * and OVMF dereferences physical pointers internally. Run the whole probe
     * under a temporary identity map; the call sites themselves stay in the
     * copied high half.
     */
    if (!secureboot_identity_prepare()) {
        observed_state = SECUREBOOT_ERROR;
        return;
    }
    struct secureboot_firmware_state firmware = secureboot_firmware_enter();
    secure_boot_status = secureboot_read_u8(get_variable, secureboot_variable,
                                            &secure_boot);
    if (secure_boot_status == EFI_NOT_FOUND ||
        secure_boot_status == EFI_UNSUPPORTED) {
        /*
         * Firmware without Secure Boot support does not publish the global
         * SecureBoot/SetupMode variables at all. That is a successful probe
         * that observed an inactive platform, not a firmware failure.
         */
        secureboot_firmware_leave(firmware);
        statistics.variable_access = true;
        observed_state = SECUREBOOT_INACTIVE;
        statistics.state = (uint32_t)observed_state;
        return;
    }
    secure_boot_ok = secure_boot_status == EFI_SUCCESS;
    setup_mode_ok = false;
    if (secure_boot_ok) {
        setup_mode_status = secureboot_read_u8(get_variable,
                                               setup_mode_variable,
                                               &setup_mode);
        setup_mode_ok = setup_mode_status == EFI_SUCCESS;
    }
    if (secure_boot_ok && setup_mode_ok) {
        statistics.audit_mode = secureboot_read_u8(get_variable,
                                                   audit_mode_variable,
                                                   &audit_mode) == EFI_SUCCESS &&
                                audit_mode != 0u;
        statistics.deployed_mode =
            secureboot_read_u8(get_variable, deployed_mode_variable,
                               &deployed_mode) == EFI_SUCCESS &&
            deployed_mode != 0u;
    }
    secureboot_firmware_leave(firmware);
    if (!secure_boot_ok || !setup_mode_ok) {
        observed_state = SECUREBOOT_ERROR;
        return;
    }

    statistics.variable_access = true;
    statistics.secure_boot = secure_boot != 0u;
    statistics.setup_mode = setup_mode != 0u;

    if (statistics.secure_boot && statistics.setup_mode) {
        observed_state = SECUREBOOT_ERROR;
    } else if (statistics.secure_boot) {
        observed_state = SECUREBOOT_ACTIVE;
    } else if (statistics.setup_mode) {
        observed_state = SECUREBOOT_SETUP;
    } else {
        observed_state = SECUREBOOT_INACTIVE;
    }
    statistics.state = (uint32_t)observed_state;
}

static bool secureboot_policy_from_name(const char *value, size_t length,
                                        enum secureboot_policy *policy)
{
    if (length == 3u && strncmp(value, "off", 3) == 0) {
        *policy = SECUREBOOT_POLICY_OFF;
        return true;
    }
    if (length == 6u && strncmp(value, "detect", 6) == 0) {
        *policy = SECUREBOOT_POLICY_DETECT;
        return true;
    }
    if (length == 7u && strncmp(value, "require", 7) == 0) {
        *policy = SECUREBOOT_POLICY_REQUIRE;
        return true;
    }
    return false;
}

int secureboot_parse_boot(const char *cmdline, enum secureboot_policy *policy,
                          bool *present)
{
    size_t position = 0;
    bool found = false;

    if (cmdline == NULL || policy == NULL || present == NULL) {
        return -UAPI_EINVAL;
    }
    *policy = SECUREBOOT_POLICY_DETECT;
    *present = false;

    while (cmdline[position] != '\0') {
        size_t start;
        size_t end;
        size_t length;
        enum secureboot_policy requested;

        while (cmdline[position] == ' ' || cmdline[position] == '\t' ||
               cmdline[position] == '\n' || cmdline[position] == '\r') {
            position++;
        }
        start = position;
        while (cmdline[position] != '\0' &&
               cmdline[position] != ' ' && cmdline[position] != '\t' &&
               cmdline[position] != '\n' && cmdline[position] != '\r') {
            position++;
        }
        end = position;
        length = end - start;
        if (length < SECUREBOOT_TOKEN_PREFIX_LENGTH ||
            strncmp(&cmdline[start], SECUREBOOT_TOKEN_PREFIX,
                    SECUREBOOT_TOKEN_PREFIX_LENGTH) != 0) {
            continue;
        }
        if (!secureboot_policy_from_name(
                &cmdline[start + SECUREBOOT_TOKEN_PREFIX_LENGTH],
                length - SECUREBOOT_TOKEN_PREFIX_LENGTH, &requested)) {
            return -UAPI_EINVAL;
        }
        *present = true;
        /*
         * A single token selects that policy, including the permissive
         * "off". If a command line repeats the token, keep the strictest
         * requested policy so a duplicated boot entry cannot weaken policy.
         */
        if (!found || requested > *policy) {
            *policy = requested;
        }
        found = true;
    }
    return 0;
}

enum secureboot_decision secureboot_evaluate(enum secureboot_policy policy,
                                             enum secureboot_state state)
{
    statistics.policy_checks++;
    if (policy == SECUREBOOT_POLICY_OFF) {
        return SECUREBOOT_DISABLED;
    }
    if (state == SECUREBOOT_ACTIVE) {
        return SECUREBOOT_BOOT_ACTIVE;
    }
    if (policy == SECUREBOOT_POLICY_REQUIRE) {
        statistics.denials++;
        return SECUREBOOT_BOOT_DENIED;
    }
    return SECUREBOOT_BOOT_INACTIVE;
}

int secureboot_apply_boot(const char *cmdline)
{
    enum secureboot_policy requested;
    enum secureboot_decision decision;
    bool present;
    int status;
    uint64_t flags;

    status = secureboot_parse_boot(cmdline, &requested, &present);
    if (status != 0) {
        pr_error("secureboot: invalid boot policy token");
        return status;
    }
    boot_policy = requested;
    boot_policy_present = present;
    statistics.policy = (uint32_t)boot_policy;
    decision = secureboot_evaluate(boot_policy, observed_state);

    flags = (uint64_t)observed_state |
            ((uint64_t)statistics.secure_boot << 8) |
            ((uint64_t)statistics.setup_mode << 9) |
            ((uint64_t)statistics.audit_mode << 10) |
            ((uint64_t)statistics.deployed_mode << 11) |
            ((uint64_t)statistics.variable_access << 12) |
            ((uint64_t)boot_policy << 16);

    if (observed_state == SECUREBOOT_ACTIVE) {
        status = lockdown_set(LOCKDOWN_INTEGRITY);
        if (status != 0 && lockdown_get() < LOCKDOWN_INTEGRITY) {
            pr_error("secureboot: could not raise lockdown");
            (void)audit_emit(AUDIT_TYPE_SECUREBOOT_DENIED, status, flags,
                             (uint64_t)boot_policy);
            return status;
        }
    }

    (void)audit_emit(AUDIT_TYPE_SECUREBOOT_STATE,
                     decision == SECUREBOOT_BOOT_DENIED ? -UAPI_EPERM : 0,
                     flags, (uint64_t)boot_policy);
    if (decision == SECUREBOOT_BOOT_DENIED) {
        pr_error("secureboot: denied policy=%s state=%s active=%u setup=%u variable_access=%u",
                 secureboot_policy_name(boot_policy),
                 secureboot_state_name(observed_state),
                 statistics.secure_boot ? 1u : 0u,
                 statistics.setup_mode ? 1u : 0u,
                 statistics.variable_access ? 1u : 0u);
        (void)audit_emit(AUDIT_TYPE_SECUREBOOT_DENIED, -UAPI_EPERM, flags,
                         (uint64_t)boot_policy);
        return -UAPI_EPERM;
    }
    return 0;
}

enum secureboot_state secureboot_get_state(void)
{
    return observed_state;
}

enum secureboot_policy secureboot_get_policy(void)
{
    return boot_policy;
}

bool secureboot_policy_present(void)
{
    return boot_policy_present;
}

bool secureboot_is_active(void)
{
    return observed_state == SECUREBOOT_ACTIVE;
}

bool secureboot_variable_access(void)
{
    return statistics.variable_access;
}

const struct secureboot_stats *secureboot_get_stats(void)
{
    return &statistics;
}

const char *secureboot_state_name(enum secureboot_state state)
{
    switch (state) {
    case SECUREBOOT_UNSUPPORTED:
        return "unsupported";
    case SECUREBOOT_INACTIVE:
        return "inactive";
    case SECUREBOOT_SETUP:
        return "setup";
    case SECUREBOOT_ACTIVE:
        return "active";
    case SECUREBOOT_ERROR:
        return "error";
    default:
        return "unknown";
    }
}

const char *secureboot_policy_name(enum secureboot_policy policy)
{
    switch (policy) {
    case SECUREBOOT_POLICY_OFF:
        return "off";
    case SECUREBOOT_POLICY_DETECT:
        return "detect";
    case SECUREBOOT_POLICY_REQUIRE:
        return "require";
    default:
        return "unknown";
    }
}

const char *secureboot_decision_name(enum secureboot_decision decision)
{
    switch (decision) {
    case SECUREBOOT_DISABLED:
        return "disabled";
    case SECUREBOOT_BOOT_INACTIVE:
        return "inactive";
    case SECUREBOOT_BOOT_ACTIVE:
        return "active";
    case SECUREBOOT_BOOT_DENIED:
        return "denied";
    default:
        return "unknown";
    }
}

void secureboot_report(void)
{
    pr_info("secureboot: firmware=%s state=%s active=%u setup=%u audit=%u deployed=%u variable_access=%u system_table=%u policy=%s checks=%llu denials=%llu",
            boot_firmware_name(),
            secureboot_state_name(observed_state),
            statistics.secure_boot ? 1u : 0u,
            statistics.setup_mode ? 1u : 0u,
            statistics.audit_mode ? 1u : 0u,
            statistics.deployed_mode ? 1u : 0u,
            statistics.variable_access ? 1u : 0u,
            statistics.system_table ? 1u : 0u,
            secureboot_policy_name(boot_policy),
            (unsigned long long)statistics.policy_checks,
            (unsigned long long)statistics.denials);
}
