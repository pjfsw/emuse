#include "bios_partition.h"
#include "bios.h"
#include "errors.h"
#include "../block_device.h"
#include "../mutex.h"

#define MAX_BIOS_PARTITIONS 4   // PM_PART_MAX_COUNT in the BIOS

// BIOS error codes the driver tells apart (errcode.i)
#define PM_ERR_DEVICE_NOT_FOUND     -17
#define PM_ERR_PARTITION_NOT_FOUND  -18

typedef struct {
    BlockDevice device;         // MUST be first: the BlockDevice * is cast back to BiosPartition *
    int partition;              // BIOS partition index
} BiosPartition;

static BiosPartition partitions[MAX_BIOS_PARTITIONS];

// The BIOS is not reentrant: one call at a time, for all partitions,
// since they are all on the same card. Locked per sector, so a long
// transfer lets other tasks get to the card in between. The sector
// calls run preemptible (bios.asm): this lock is all that keeps a
// second task out of them, so every call to them must hold it.
static Mutex bios_lock;

/*
 * Translate a BIOS error code into an errors.h code. Missing devices
 * and partitions become -ENXIO; everything else (MMC command failures,
 * timeouts, ...) is the card failing, -EIO.
 */
static int translate_error(int bios_error) {
    if ((bios_error == PM_ERR_DEVICE_NOT_FOUND) || (bios_error == PM_ERR_PARTITION_NOT_FOUND)) {
        return -ENXIO;
    }
    return -EIO;
}

/* True if count sectors starting at sector are all on the device */
static bool is_inside(BlockDevice *device, uint32_t sector, uint32_t count) {
    return (sector < device->sector_count) && (count <= (device->sector_count - sector));
}

static int bios_partition_read(REG("a0") BlockDevice *device, REG("d0") uint32_t sector,
                               REG("a1") void *buffer, REG("d1") uint32_t count) {
    BiosPartition *partition = (BiosPartition *)device;
    if (!is_inside(device, sector, count)) {
        return -EINVAL;
    }
    uint8_t *destination = buffer;
    for (uint32_t i = 0; i < count; i++) {
        mutex_lock(&bios_lock);
        int result = bios_read_partition_sector(partition->partition, sector + i, destination);
        mutex_unlock(&bios_lock);
        if (result != 0) {
            return translate_error(result);
        }
        destination += SECTOR_SIZE;
    }
    return 0;
}

static int bios_partition_write(REG("a0") BlockDevice *device, REG("d0") uint32_t sector,
                                REG("a1") const void *buffer, REG("d1") uint32_t count) {
    BiosPartition *partition = (BiosPartition *)device;
    if (!is_inside(device, sector, count)) {
        return -EINVAL;
    }
    const uint8_t *source = buffer;
    for (uint32_t i = 0; i < count; i++) {
        mutex_lock(&bios_lock);
        int result = bios_write_partition_sector(partition->partition, sector + i, source);
        mutex_unlock(&bios_lock);
        if (result != 0) {
            return translate_error(result);
        }
        source += SECTOR_SIZE;
    }
    return 0;
}

static const BlockDeviceOps bios_partition_ops = {
    .read = bios_partition_read,
    .write = bios_partition_write
};

int bios_partition_init(void) {
    int registered = 0;
    BiosPartitionInfo info;
    mutex_lock(&bios_lock);
    int count = bios_partition_count();
    mutex_unlock(&bios_lock);
    for (int i = 0; (i < count) && (i < MAX_BIOS_PARTITIONS); i++) {
        mutex_lock(&bios_lock);
        int result = bios_partition_info(i, &info);
        mutex_unlock(&bios_lock);
        if (result != 0) {
            continue;
        }
        BiosPartition *partition = &partitions[i];
        partition->device.ops = &bios_partition_ops;
        partition->device.sector_count = info.size;
        partition->partition = i;
        if (block_device_register(&partition->device) >= 0) {
            registered++;
        }
    }
    return registered;
}
