#include "block_device.h"
#include "irq.h"

static BlockDevice *devices[MAX_BLOCK_DEVICES];
static int device_count;

int block_device_register(BlockDevice *device) {
    uint16_t sr = irq_save();   // Two drivers registering at once must not get the same number
    int index = -1;
    if (device_count < MAX_BLOCK_DEVICES) {
        index = device_count++;
        devices[index] = device;
    }
    irq_restore(sr);
    return index;
}

BlockDevice *block_device_get(int index) {
    if ((index < 0) || (index >= device_count)) {
        return NULL;
    }
    return devices[index];
}

int k_read_sector(REG("d1") int index, REG("a1") void *buffer, REG("d2") uint32_t sector) {
    BlockDevice *device = block_device_get(index);
    if ((device == NULL) || (buffer == NULL)) {
        return -1;
    }
    return device->ops->read(device, sector, buffer, 1);
}
