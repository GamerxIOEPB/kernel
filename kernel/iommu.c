#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/acpi.h>
#include <kernel/compiler.h>
#include <kernel/io.h>
#include <kernel/iommu.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/paging.h>
#include <kernel/pci.h>
#include <kernel/pmm.h>
#include <kernel/string.h>

#define DMAR_VER_REG   0x000u
#define DMAR_CAP_REG   0x008u
#define DMAR_ECAP_REG  0x010u
#define DMAR_GCMD_REG  0x018u
#define DMAR_GSTS_REG  0x01Cu
#define DMAR_RTADDR_REG 0x020u
#define DMAR_FSTS_REG  0x034u
#define DMAR_FECTL_REG 0x038u
#define DMAR_IQH_REG   0x080u
#define DMAR_IQT_REG   0x088u
#define DMAR_IQA_REG   0x090u
#define DMAR_ICS_REG   0x09Cu
#define DMAR_IRTA_REG  0x0B8u
#define DMAR_FRCD_REG  0x220u

#define DMAR_GCMD_TE   (1u << 31)
#define DMAR_GCMD_SRTP (1u << 30)
#define DMAR_GCMD_QIE  (1u << 26)
#define DMAR_GCMD_IRE  (1u << 25)
#define DMAR_GCMD_SIRTP (1u << 24)
#define DMAR_GSTS_TES  (1u << 31)
#define DMAR_GSTS_RTPS (1u << 30)
#define DMAR_GSTS_QIES (1u << 26)
#define DMAR_GSTS_IRES (1u << 25)
#define DMAR_GSTS_IRTPS (1u << 24)

#define DMAR_FSTS_PFO  0x1u
#define DMAR_FSTS_PPF  0x2u
#define DMAR_FSTS_IQE  0x10u

#define DMAR_ECAP_QI   (1ull << 1)
#define DMAR_ECAP_IR   (1ull << 3)

#define IOMMU_SLPT_PRESENT (1ull << 0)
#define IOMMU_SLPT_WRITE   (1ull << 1)
#define IOMMU_SLPT_HUGE    (1ull << 7)
#define IOMMU_SLPT_ADDRESS 0x000FFFFFFFFFF000ull

#define IOMMU_CONTEXT_AW_48 2ull
#define IOMMU_CONTEXT_DID(domain) ((uint64_t)(domain) << 8)

#define IOMMU_QI_CC_GLOBAL  0x11ull
#define IOMMU_QI_IOTLB_GLOBAL 0x12ull
#define IOMMU_QI_IEC_GLOBAL 0x14ull
#define IOMMU_QI_WAIT       0x45ull

#define IOMMU_IRTE_VECTOR_SHIFT 16
#define IOMMU_IRTE_DEST_SHIFT   40

#define IOMMU_IDENTITY_LIMIT 0x100000000ull
#define IOMMU_2MIB 0x200000ull
#define IOMMU_1GIB  0x40000000ull

static volatile uint8_t *iommu_mmio;
static bool iommu_initialized;
static bool iommu_translation_enabled;
static bool iommu_ir_active;
static bool iommu_qi_enabled;
static uint64_t dmar_base;
static uint32_t dmar_version;
static uint64_t dmar_cap;
static uint64_t dmar_ecap;
static uint32_t dmar_drhd_count;
static uint8_t dmar_drhd_flags;
static uint8_t dmar_host_address_width;

static uint64_t root_physical;
static uint8_t *root_virtual;
static uint64_t context_tables_physical;
static uint8_t *context_tables_virtual;

static struct iommu_domain identity_domain;
static struct iommu_domain domains[IOMMU_MAX_DOMAINS];

static uint64_t qi_physical;
static uint8_t *qi_virtual;
static uint16_t qi_tail;
static uint32_t iommu_gcmd;

static uint64_t irt_physical;
static uint8_t *irt_virtual;
static uint64_t ir_allocated[IOMMU_MAX_IRTE / 64u];
static uint32_t ir_allocated_count;

static uint32_t iommu_faults;

static inline void iommu_barrier(void)
{
    __asm__ volatile("mfence" : : : "memory");
}

static uint32_t iommu_read32(uint32_t offset)
{
    return *(volatile uint32_t *)(iommu_mmio + offset);
}

static void iommu_write32(uint32_t offset, uint32_t value)
{
    *(volatile uint32_t *)(iommu_mmio + offset) = value;
    iommu_barrier();
}

static uint64_t iommu_read64(uint32_t offset)
{
    return *(volatile uint64_t *)(iommu_mmio + offset);
}

static void iommu_write64(uint32_t offset, uint64_t value)
{
    *(volatile uint64_t *)(iommu_mmio + offset) = value;
    iommu_barrier();
}

/*
 * GCMD is write-only: reading it back returns zero. Keep a shadow of the
 * command bits so enabling one interface does not silently disable another.
 */
static void iommu_command(uint32_t bits)
{
    iommu_gcmd |= bits;
    iommu_write32(DMAR_GCMD_REG, iommu_gcmd);
}

static bool iommu_wait_status(uint32_t bit, bool set)
{
    for (uint32_t attempt = 0; attempt < 100000u; attempt++) {
        bool observed = (iommu_read32(DMAR_GSTS_REG) & bit) != 0;

        if (observed == set) {
            return true;
        }
        cpu_relax();
    }
    return false;
}

static bool iommu_parse_dmar(void)
{
    const struct acpi_table_ref *reference = acpi_find_table("DMAR");
    const uint8_t *table;
    uint32_t length;
    uint32_t offset = 48u;

    if (reference == NULL || reference->header == NULL) {
        return false;
    }
    table = (const uint8_t *)reference->header;
    length = reference->header->length;
    if (length < 48u) {
        return false;
    }

    dmar_host_address_width = (uint8_t)(table[36] & 0x3Fu);
    pr_info("iommu: DMAR host_width=%u flags=0x%x length=%u",
            (unsigned int)dmar_host_address_width, (unsigned int)table[37],
            (unsigned int)length);

    while (offset + 4u <= length) {
        uint16_t type;
        uint16_t entry_length;

        memcpy(&type, table + offset, sizeof(type));
        memcpy(&entry_length, table + offset + 2u, sizeof(entry_length));
        if (entry_length < 4u || entry_length > length - offset) {
            break;
        }
        if (type == 0u && entry_length >= 16u) {
            uint8_t flags = table[offset + 4u];
            uint16_t segment;
            uint64_t base;

            memcpy(&segment, table + offset + 6u, sizeof(segment));
            memcpy(&base, table + offset + 8u, sizeof(base));
            dmar_drhd_count++;
            pr_info("iommu: DRHD[%u] base=0x%llx segment=%u flags=0x%x",
                    (unsigned int)(dmar_drhd_count - 1u),
                    (unsigned long long)base, (unsigned int)segment,
                    (unsigned int)flags);
            if (dmar_base == 0 && segment == 0u && base != 0) {
                dmar_base = base;
                dmar_drhd_flags = flags;
            }
        }
        offset += entry_length;
    }
    return dmar_base != 0;
}

static uint64_t iommu_alloc_table(void)
{
    uint64_t physical = pmm_alloc_frame();

    if (physical == 0) {
        return 0;
    }
    memset(paging_phys_to_virt(physical), 0, KERNEL_PAGE_SIZE);
    return physical;
}

static uint64_t iommu_build_identity_tables(void)
{
    uint64_t pml4 = iommu_alloc_table();
    uint64_t pdpt;
    uint64_t *pml4_virtual;

    if (pml4 == 0) {
        return 0;
    }
    pdpt = iommu_alloc_table();
    if (pdpt == 0) {
        pmm_free_frame(pml4);
        return 0;
    }
    pml4_virtual = paging_phys_to_virt(pml4);
    pml4_virtual[0] = pdpt | IOMMU_SLPT_PRESENT | IOMMU_SLPT_WRITE;

    for (uint64_t region = 0; region < IOMMU_IDENTITY_LIMIT;
         region += IOMMU_1GIB) {
        uint64_t pd = iommu_alloc_table();
        uint64_t *pd_virtual;
        uint64_t *pdpt_virtual = paging_phys_to_virt(pdpt);

        if (pd == 0) {
            return 0;
        }
        pdpt_virtual[region / IOMMU_1GIB] =
            pd | IOMMU_SLPT_PRESENT | IOMMU_SLPT_WRITE;
        pd_virtual = paging_phys_to_virt(pd);
        for (uint64_t index = 0; index < 512u; index++) {
            uint64_t physical = region + index * IOMMU_2MIB;

            pd_virtual[index] = physical | IOMMU_SLPT_PRESENT |
                                IOMMU_SLPT_WRITE | IOMMU_SLPT_HUGE;
        }
    }
    return pml4;
}

static bool iommu_setup_tables(void)
{
    root_physical = iommu_alloc_table();
    if (root_physical == 0) {
        return false;
    }
    root_virtual = paging_phys_to_virt(root_physical);

    /*
     * One 4 KiB context table per bus keeps a device-specific domain change
     * isolated from every other bus. The table is contiguous so a root entry
     * is a simple base plus bus offset.
     */
    context_tables_physical = pmm_alloc_frames(256u);
    if (context_tables_physical == 0) {
        return false;
    }
    context_tables_virtual = paging_phys_to_virt(context_tables_physical);

    identity_domain.used = true;
    identity_domain.id = IOMMU_IDENTITY_DOMAIN;
    identity_domain.attached = 0;
    identity_domain.mapped_pages = 0;
    identity_domain.pml4_physical = iommu_build_identity_tables();
    if (identity_domain.pml4_physical == 0) {
        return false;
    }

    for (uint32_t bus = 0; bus < 256u; bus++) {
        uint64_t context_physical = context_tables_physical +
                                    (uint64_t)bus * KERNEL_PAGE_SIZE;
        uint64_t *root_entry = (uint64_t *)(root_virtual + bus * 16u);

        root_entry[0] = context_physical | IOMMU_SLPT_PRESENT;
        root_entry[1] = 0;

        for (uint32_t devfn = 0; devfn < 256u; devfn++) {
            uint8_t *context = context_tables_virtual +
                               (uint64_t)bus * KERNEL_PAGE_SIZE +
                               (uint64_t)devfn * 16u;

            *(uint64_t *)(context + 0u) =
                identity_domain.pml4_physical | IOMMU_SLPT_PRESENT;
            *(uint64_t *)(context + 8u) =
                IOMMU_CONTEXT_AW_48 |
                IOMMU_CONTEXT_DID(IOMMU_IDENTITY_DOMAIN);
        }
    }
    iommu_barrier();
    return true;
}

static bool iommu_submit_invalidation(uint64_t descriptor)
{
    uint64_t *ring = (uint64_t *)qi_virtual;
    uint16_t first = qi_tail;
    uint16_t second = (uint16_t)((first + 1u) & 0xFFu);

    if (!iommu_qi_enabled || qi_virtual == NULL) {
        return false;
    }

    ring[first * 2u] = descriptor;
    ring[first * 2u + 1u] = 0;
    ring[second * 2u] = IOMMU_QI_WAIT;
    ring[second * 2u + 1u] = 0;
    qi_tail = (uint16_t)((second + 1u) & 0xFFu);
    iommu_barrier();
    iommu_write64(DMAR_IQT_REG, (uint64_t)qi_tail << 4);

    for (uint32_t attempt = 0; attempt < 100000u; attempt++) {
        if (iommu_read64(DMAR_IQH_REG) == ((uint64_t)qi_tail << 4)) {
            return true;
        }
        cpu_relax();
    }
    pr_error("iommu: queued invalidation timeout tail=%u head=0x%llx fsts=0x%x",
             (unsigned int)qi_tail,
             (unsigned long long)iommu_read64(DMAR_IQH_REG),
             (unsigned int)iommu_read32(DMAR_FSTS_REG));
    iommu_write32(DMAR_FSTS_REG, DMAR_FSTS_IQE);
    return false;
}

static bool iommu_setup_qi(void)
{
    qi_physical = iommu_alloc_table();
    if (qi_physical == 0) {
        return false;
    }
    qi_virtual = paging_phys_to_virt(qi_physical);
    qi_tail = 0;
    iommu_write64(DMAR_IQA_REG, qi_physical);
    iommu_write64(DMAR_IQH_REG, 0);
    iommu_write64(DMAR_IQT_REG, 0);
    iommu_write32(DMAR_FSTS_REG, DMAR_FSTS_IQE);
    iommu_command(DMAR_GCMD_QIE);
    if (!iommu_wait_status(DMAR_GSTS_QIES, true)) {
        pr_error("iommu: queued invalidation enable timed out");
        return false;
    }
    iommu_qi_enabled = true;
    return true;
}

static bool iommu_enable_translation(void)
{
    iommu_write64(DMAR_RTADDR_REG, root_physical);
    iommu_command(DMAR_GCMD_SRTP);
    if (!iommu_wait_status(DMAR_GSTS_RTPS, true)) {
        pr_error("iommu: root table pointer set timed out");
        return false;
    }
    iommu_command(DMAR_GCMD_TE);
    if (!iommu_wait_status(DMAR_GSTS_TES, true)) {
        pr_error("iommu: DMA translation enable timed out");
        return false;
    }
    iommu_translation_enabled = true;
    (void)iommu_submit_invalidation(IOMMU_QI_CC_GLOBAL);
    (void)iommu_submit_invalidation(IOMMU_QI_IOTLB_GLOBAL);
    return true;
}

static bool iommu_setup_ir(void)
{
    irt_physical = iommu_alloc_table();
    if (irt_physical == 0) {
        return false;
    }
    irt_virtual = paging_phys_to_virt(irt_physical);
    memset(ir_allocated, 0, sizeof(ir_allocated));
    ir_allocated_count = 0;
    iommu_write64(DMAR_IRTA_REG, irt_physical | 7u);
    iommu_command(DMAR_GCMD_SIRTP);
    if (!iommu_wait_status(DMAR_GSTS_IRTPS, true)) {
        pr_error("iommu: interrupt remap table pointer set timed out");
        return false;
    }
    iommu_command(DMAR_GCMD_IRE);
    if (!iommu_wait_status(DMAR_GSTS_IRES, true)) {
        pr_error("iommu: interrupt remapping enable timed out");
        return false;
    }
    iommu_ir_active = true;
    (void)iommu_submit_invalidation(IOMMU_QI_IEC_GLOBAL);
    return true;
}

bool iommu_init(void)
{
    uint64_t page;

    if (iommu_initialized) {
        return iommu_translation_enabled;
    }
    iommu_initialized = true;

    if (!iommu_parse_dmar()) {
        pr_warn("iommu: no usable DMAR/DRHD; DMA remapping disabled");
        return false;
    }

    page = dmar_base & ~(KERNEL_PAGE_SIZE - 1u);
    if (!paging_map_page(IOMMU_MMIO_WINDOW_BASE, page,
                         PAGE_WRITE | PAGE_PCD | PAGE_PWT | PAGE_NX |
                             PAGE_GLOBAL)) {
        pr_error("iommu: could not map register window 0x%llx",
                 (unsigned long long)dmar_base);
        return false;
    }
    iommu_mmio = (volatile uint8_t *)(uintptr_t)(
        IOMMU_MMIO_WINDOW_BASE + (dmar_base & (KERNEL_PAGE_SIZE - 1u)));

    dmar_version = iommu_read32(DMAR_VER_REG);
    dmar_cap = iommu_read64(DMAR_CAP_REG);
    dmar_ecap = iommu_read64(DMAR_ECAP_REG);
    pr_info("iommu: version=0x%x cap=0x%llx ecap=0x%llx drhd=%u flags=0x%x",
            (unsigned int)dmar_version, (unsigned long long)dmar_cap,
            (unsigned long long)dmar_ecap, (unsigned int)dmar_drhd_count,
            (unsigned int)dmar_drhd_flags);

    if ((dmar_ecap & DMAR_ECAP_QI) == 0) {
        pr_error("iommu: queued invalidation is not supported");
        return false;
    }
    if (!iommu_setup_tables()) {
        pr_error("iommu: root/context/identity table setup failed");
        return false;
    }
    if (!iommu_setup_qi()) {
        return false;
    }
    if (!iommu_enable_translation()) {
        return false;
    }

    /*
     * Fault reporting is polled by iommu_poll_fault(). Mask the hardware
     * fault interrupt so a fault does not arrive as an unexpected vector.
     */
    iommu_write32(DMAR_FECTL_REG, iommu_read32(DMAR_FECTL_REG) | 0x80000000u);

    if ((dmar_ecap & DMAR_ECAP_IR) != 0) {
        if (!iommu_setup_ir()) {
            pr_warn("iommu: interrupt remapping unavailable");
        }
    } else {
        pr_warn("iommu: hardware does not advertise interrupt remapping");
    }

    iommu_report();
    return true;
}

void iommu_report(void)
{
    if (!iommu_initialized) {
        pr_info("iommu: not initialized");
        return;
    }
    pr_info("iommu: DMA translation=%u identity_domain=%u ir=%u irtes=%u faults=%u",
            iommu_translation_enabled ? 1u : 0u,
            (unsigned int)IOMMU_IDENTITY_DOMAIN,
            iommu_ir_active ? 1u : 0u,
            (unsigned int)ir_allocated_count, (unsigned int)iommu_faults);
}

bool iommu_available(void)
{
    return iommu_initialized && iommu_mmio != NULL && dmar_base != 0;
}

bool iommu_enabled(void)
{
    return iommu_translation_enabled;
}

bool iommu_ir_enabled(void)
{
    return iommu_ir_active;
}

uint64_t iommu_dmar_base(void)
{
    return dmar_base;
}

uint32_t iommu_dmar_version(void)
{
    return dmar_version;
}

uint64_t iommu_capabilities(void)
{
    return dmar_cap;
}

uint64_t iommu_extended_capabilities(void)
{
    return dmar_ecap;
}

uint32_t iommu_drhd_count(void)
{
    return dmar_drhd_count;
}

uint32_t iommu_fault_count(void)
{
    return iommu_faults;
}

bool iommu_fault_pending(void)
{
    return iommu_translation_enabled &&
           (iommu_read32(DMAR_FSTS_REG) & DMAR_FSTS_PPF) != 0;
}

bool iommu_poll_fault(void)
{
    uint32_t status;
    uint64_t high;
    uint64_t low;

    if (!iommu_translation_enabled) {
        return false;
    }
    status = iommu_read32(DMAR_FSTS_REG);
    if ((status & DMAR_FSTS_PPF) == 0) {
        return false;
    }
    low = iommu_read64(DMAR_FRCD_REG);
    high = iommu_read64(DMAR_FRCD_REG + 8u);
    pr_warn("iommu: fault source=0x%04x reason=0x%02x address=0x%llx raw=0x%llx:0x%llx",
            (unsigned int)(high & 0xFFFFu),
            (unsigned int)((high >> 24) & 0xFFu),
            (unsigned long long)(low & IOMMU_SLPT_ADDRESS),
            (unsigned long long)high, (unsigned long long)low);
    iommu_write64(DMAR_FRCD_REG + 8u, 1ull << 63);
    iommu_write32(DMAR_FSTS_REG,
                  status & (DMAR_FSTS_PFO | DMAR_FSTS_PPF | DMAR_FSTS_IQE));
    iommu_faults++;
    return true;
}

void iommu_clear_faults(void)
{
    uint32_t status;

    if (!iommu_translation_enabled) {
        return;
    }
    iommu_write64(DMAR_FRCD_REG + 8u, 1ull << 63);
    status = iommu_read32(DMAR_FSTS_REG);
    iommu_write32(DMAR_FSTS_REG,
                  status & (DMAR_FSTS_PFO | DMAR_FSTS_PPF | DMAR_FSTS_IQE));
}

struct iommu_domain *iommu_identity_domain(void)
{
    return identity_domain.used ? &identity_domain : NULL;
}

struct iommu_domain *iommu_domain_create(void)
{
    for (uint32_t index = 0; index < IOMMU_MAX_DOMAINS; index++) {
        struct iommu_domain *domain = &domains[index];
        uint64_t pml4;

        if (domain->used) {
            continue;
        }
        pml4 = iommu_alloc_table();
        if (pml4 == 0) {
            return NULL;
        }
        memset(domain, 0, sizeof(*domain));
        domain->used = true;
        domain->id = (uint16_t)(2u + index);
        domain->pml4_physical = pml4;
        return domain;
    }
    return NULL;
}

static void iommu_free_slpt(uint64_t pml4)
{
    uint64_t *pml4_virtual;
    uint64_t *pdpt_virtual;

    if (pml4 == 0) {
        return;
    }
    pml4_virtual = paging_phys_to_virt(pml4);
    for (uint32_t pml4_index = 0; pml4_index < 512u; pml4_index++) {
        uint64_t pdpt = pml4_virtual[pml4_index] & IOMMU_SLPT_ADDRESS;

        if ((pml4_virtual[pml4_index] & IOMMU_SLPT_PRESENT) == 0 ||
            pdpt == 0) {
            continue;
        }
        pdpt_virtual = paging_phys_to_virt(pdpt);
        for (uint32_t pdpt_index = 0; pdpt_index < 512u; pdpt_index++) {
            uint64_t pd = pdpt_virtual[pdpt_index] & IOMMU_SLPT_ADDRESS;

            if ((pdpt_virtual[pdpt_index] & IOMMU_SLPT_PRESENT) == 0 ||
                pd == 0) {
                continue;
            }
            {
                uint64_t *pd_virtual = paging_phys_to_virt(pd);

                for (uint32_t pd_index = 0; pd_index < 512u; pd_index++) {
                    uint64_t pt =
                        pd_virtual[pd_index] & IOMMU_SLPT_ADDRESS;

                    if ((pd_virtual[pd_index] & IOMMU_SLPT_PRESENT) == 0 ||
                        pt == 0 ||
                        (pd_virtual[pd_index] & IOMMU_SLPT_HUGE) != 0) {
                        continue;
                    }
                    pmm_free_frame(pt);
                }
            }
            pmm_free_frame(pd);
        }
        pmm_free_frame(pdpt);
    }
    pmm_free_frame(pml4);
}

void iommu_domain_destroy(struct iommu_domain *domain)
{
    if (domain == NULL || !domain->used || domain == &identity_domain) {
        return;
    }
    iommu_free_slpt(domain->pml4_physical);
    memset(domain, 0, sizeof(*domain));
}

static bool iommu_get_or_allocate_table(uint64_t *entry, uint64_t *physical)
{
    uint64_t address;

    if ((*entry & IOMMU_SLPT_PRESENT) != 0) {
        *physical = *entry & IOMMU_SLPT_ADDRESS;
        return *physical != 0;
    }
    address = iommu_alloc_table();
    if (address == 0) {
        return false;
    }
    *entry = address | IOMMU_SLPT_PRESENT | IOMMU_SLPT_WRITE;
    *physical = address;
    return true;
}

bool iommu_domain_map(struct iommu_domain *domain, uint64_t iova,
                      uint64_t physical, size_t size, bool writable)
{
    uint64_t end;

    if (domain == NULL || !domain->used || domain == &identity_domain ||
        size == 0 || (iova & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (physical & (KERNEL_PAGE_SIZE - 1u)) != 0 ||
        (size & (KERNEL_PAGE_SIZE - 1u)) != 0) {
        return false;
    }
    if (iova > UINT64_MAX - size || physical > UINT64_MAX - size) {
        return false;
    }
    end = iova + size;

    while (iova < end) {
        uint64_t pml4_index = (iova >> 39) & 0x1FFu;
        uint64_t pdpt_index = (iova >> 30) & 0x1FFu;
        uint64_t pd_index = (iova >> 21) & 0x1FFu;
        uint64_t pt_index = (iova >> 12) & 0x1FFu;
        uint64_t pdpt;
        uint64_t pd;
        uint64_t pt;
        uint64_t *pml4_virtual = paging_phys_to_virt(domain->pml4_physical);
        uint64_t *pdpt_virtual;
        uint64_t *pd_virtual;
        uint64_t *pt_virtual;

        if (!iommu_get_or_allocate_table(&pml4_virtual[pml4_index], &pdpt)) {
            return false;
        }
        pdpt_virtual = paging_phys_to_virt(pdpt);
        if (!iommu_get_or_allocate_table(&pdpt_virtual[pdpt_index], &pd)) {
            return false;
        }
        pd_virtual = paging_phys_to_virt(pd);
        if ((pd_virtual[pd_index] & IOMMU_SLPT_HUGE) != 0) {
            return false;
        }
        if (!iommu_get_or_allocate_table(&pd_virtual[pd_index], &pt)) {
            return false;
        }
        pt_virtual = paging_phys_to_virt(pt);
        pt_virtual[pt_index] = (physical & IOMMU_SLPT_ADDRESS) |
                               IOMMU_SLPT_PRESENT |
                               (writable ? IOMMU_SLPT_WRITE : 0);
        domain->mapped_pages++;
        iova += KERNEL_PAGE_SIZE;
        physical += KERNEL_PAGE_SIZE;
    }
    iommu_barrier();
    if (domain->attached != 0) {
        (void)iommu_submit_invalidation(IOMMU_QI_IOTLB_GLOBAL);
    }
    return true;
}

bool iommu_attach(struct pci_device *device, struct iommu_domain *domain)
{
    uint8_t *context;
    uint64_t lo;
    uint64_t hi;
    uint32_t devfn;

    if (device == NULL || !device->used || domain == NULL || !domain->used ||
        !iommu_translation_enabled) {
        return false;
    }
    if (device->iommu_domain == domain) {
        return true;
    }
    devfn = ((uint32_t)device->address.slot << 3) |
            (device->address.function & 0x7u);
    context = context_tables_virtual +
              (uint64_t)device->address.bus * KERNEL_PAGE_SIZE +
              (uint64_t)devfn * 16u;
    lo = domain->pml4_physical | IOMMU_SLPT_PRESENT;
    hi = IOMMU_CONTEXT_AW_48 | IOMMU_CONTEXT_DID(domain->id);
    *(uint64_t *)(context + 0u) = lo;
    *(uint64_t *)(context + 8u) = hi;
    iommu_barrier();

    if (device->iommu_domain != NULL &&
        device->iommu_domain->used &&
        device->iommu_domain->attached != 0) {
        device->iommu_domain->attached--;
    }
    domain->attached++;
    device->iommu_domain = domain;

    (void)iommu_submit_invalidation(IOMMU_QI_CC_GLOBAL);
    (void)iommu_submit_invalidation(IOMMU_QI_IOTLB_GLOBAL);
    return true;
}

bool iommu_detach(struct pci_device *device)
{
    return iommu_attach(device, &identity_domain);
}

int iommu_ir_alloc(uint8_t vector, uint32_t destination_apic_id)
{
    if (!iommu_ir_active || irt_virtual == NULL) {
        return -1;
    }
    for (uint32_t index = 0; index < IOMMU_MAX_IRTE; index++) {
        uint64_t mask = 1ull << (index % 64u);

        if ((ir_allocated[index / 64u] & mask) != 0) {
            continue;
        }
        ir_allocated[index / 64u] |= mask;
        ir_allocated_count++;
        if (!iommu_ir_program((int)index, vector, destination_apic_id)) {
            ir_allocated[index / 64u] &= ~mask;
            ir_allocated_count--;
            return -1;
        }
        return (int)index;
    }
    return -1;
}

bool iommu_ir_program(int handle, uint8_t vector,
                      uint32_t destination_apic_id)
{
    uint64_t *entry;

    if (!iommu_ir_active || irt_virtual == NULL || handle < 0 ||
        handle >= (int)IOMMU_MAX_IRTE) {
        return false;
    }
    entry = (uint64_t *)(irt_virtual + (uint64_t)handle * 16u);
    entry[0] = IOMMU_SLPT_PRESENT |
               ((uint64_t)vector << IOMMU_IRTE_VECTOR_SHIFT) |
               ((uint64_t)(destination_apic_id & 0xFFu)
                << IOMMU_IRTE_DEST_SHIFT);
    entry[1] = 0;
    iommu_barrier();
    return iommu_submit_invalidation(IOMMU_QI_IEC_GLOBAL);
}

bool iommu_ir_free(int handle)
{
    uint64_t *entry;

    if (!iommu_ir_active || irt_virtual == NULL || handle < 0 ||
        handle >= (int)IOMMU_MAX_IRTE) {
        return false;
    }
    if ((ir_allocated[(uint32_t)handle / 64u] &
         (1ull << ((uint32_t)handle % 64u))) == 0) {
        return false;
    }
    ir_allocated[(uint32_t)handle / 64u] &=
        ~(1ull << ((uint32_t)handle % 64u));
    ir_allocated_count--;
    entry = (uint64_t *)(irt_virtual + (uint64_t)handle * 16u);
    entry[0] = 0;
    entry[1] = 0;
    iommu_barrier();
    return iommu_submit_invalidation(IOMMU_QI_IEC_GLOBAL);
}

uint32_t iommu_ir_count(void)
{
    return ir_allocated_count;
}
