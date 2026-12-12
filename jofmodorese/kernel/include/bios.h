#ifndef KERNEL_BIOS_H
#define KERNEL_BIOS_H

#include "arch.h"
#include "types.h"

/* Temporary BIOS console access (arch/m68k/bios.asm) */
void bios_putc(REG("d0") int c);
void bios_puts(REG("a1") const char *s);
int  bios_getc(void);     /* Not after vectors_configure, the kernel owns the UART input */
void bios_put_hex32(REG("d0") uint32_t value);
void bios_put_hex16(REG("d0") uint16_t value);
uint32_t bios_mem_avail(void);
void *bios_mem_alloc(REG("d0") uint32_t bytes);

// The BIOS partitions (PM_* in rootlib.i), 32 bytes
typedef struct {
    uint32_t device;            // PM_DEVICE
    uint16_t index;             // PM_INDEX
    uint8_t  type;              // PM_TYPE: partition type from the MBR
    uint8_t  flags;             // PM_FLAGS
    uint32_t start;             // PM_PSTART: first sector on the card
    uint32_t size;              // PM_PSIZE: size in sectors
    uint32_t read;              // PM_READ
    uint32_t write;             // PM_WRITE
    uint32_t name;              // PM_NAME
    uint32_t reserved;          // PM_RESERVED
} BiosPartitionInfo;

/* Read or write one 512-byte sector, numbered from the start of the partition. Return 0, or a BIOS error code */
int bios_read_partition_sector(REG("d0") int partition, REG("d1") uint32_t sector, REG("a0") void *buffer);
int bios_write_partition_sector(REG("d0") int partition, REG("d1") uint32_t sector, REG("a0") const void *buffer);

/* The number of partitions the BIOS found on the card */
int bios_partition_count(void);

/* Fill in info for a partition. Returns 0, or a BIOS error code */
int bios_partition_info(REG("d0") int partition, REG("a0") BiosPartitionInfo *info);

#endif
