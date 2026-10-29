#ifndef KERNEL_ATA_H
#define KERNEL_ATA_H

#include <stdbool.h>
#include <stdint.h>

bool ata_init(void);
bool ata_present(void);
uint64_t ata_sector_count(void);
bool ata_read_sectors(uint64_t lba, uint32_t count, void *buffer);
bool ata_write_sectors(uint64_t lba, uint32_t count, const void *buffer);

bool ata_slave_present(void);
uint64_t ata_slave_sector_count(void);
bool ata_slave_read_sectors(uint64_t lba, uint32_t count, void *buffer);
bool ata_slave_write_sectors(uint64_t lba, uint32_t count,
                             const void *buffer);

void ata_report(void);

#endif /* KERNEL_ATA_H */
