#include "bios_partition.h"
#include "bios.h"
#include "../block_device.h"
#include "../mutex.h"

#define MAX_BIOS_PARTITIONS 4   // PM_PART_MAX_COUNT in the BIOS

typedef struct {
    BlockDevice device;         // MUST be first: the BlockDevice * is cast back to BiosPartition *
    int partition;              // BIOS partition index
} BiosPartition;

static BiosPartition partitions[MAX_BIOS_PARTITIONS];

// The BIOS is not reentrant: one call at a time, for all partitions,
// since they are all on the same card. Locked per sector, so a long
// transfer lets other tasks get to the card in between.
static Mutex bios_lock;

/* True if count sectors starting at sector are all on the device */
static bool is_inside(BlockDevice *device, uint32_t sector, uint32_t count) {
    return (sector < device->sector_count) && (count <= (device->sector_count - sector));
}

static int bios_partition_read(REG("a0") BlockDevice *device, REG("d0") uint32_t sector,
                               REG("a1") void *buffer, REG("d1") uint32_t count) {
    BiosPartition *partition = (BiosPartition *)device;
    if (!is_inside(device, sector, count)) {
        return -1;
    }
    uint8_t *destination = buffer;
    for (uint32_t i = 0; i < count; i++) {
        mutex_lock(&bios_lock);
        int result = bios_read_partition_sector(partition->partition, sector + i, destination);
        mutex_unlock(&bios_lock);
        if (result != 0) {
            return -1;          // TODO: an error code from errors.h (step 2)
        }
        destination += SECTOR_SIZE;
    }
    return 0;
}

static int bios_partition_write(REG("a0") BlockDevice *device, REG("d0") uint32_t sector,
                                REG("a1") const void *buffer, REG("d1") uint32_t count) {
    BiosPartition *partition = (BiosPartition *)device;
    if (!is_inside(device, sector, count)) {
        return -1;
    }
    const uint8_t *source = buffer;
    for (uint32_t i = 0; i < count; i++) {
        mutex_lock(&bios_lock);
        int result = bios_write_partition_sector(partition->partition, sector + i, source);
        mutex_unlock(&bios_lock);
        if (result != 0) {
            return -1;          // TODO: an error code from errors.h (step 2)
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
