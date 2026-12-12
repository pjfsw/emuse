#ifndef _BIOS_PARTITION_H
#define _BIOS_PARTITION_H

/*
 * Block device driver for the partitions the BIOS knows, through its
 * partition sector calls. Registers one BlockDevice per partition and
 * returns how many. Only from task context: it uses a mutex.
 */
int bios_partition_init(void);

#endif
