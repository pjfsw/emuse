#include "loaded_driver.h"
#include "driver.h"
#include "types.h"
#include "errors.h"
#include "allocator.h"
#include "console.h"
#include "kstring.h"
#include "loader.h"
#include "mutex.h"
#include "path.h"

#define MAX_DRIVERS 4
#define DRIVER_DIRECTORY "DEVS:"

// The memory of the driver at index i belongs to OWNER_DRIVERS + i
typedef struct {
    const DriverHeader *header; // NULL: a free place
    CharDevice *device;         // What it has overridden the console with, or NULL
    InterruptHandler interrupt; // Or NULL. Read by driver_interrupt at any time
} Driver;

static Driver drivers[MAX_DRIVERS];

// Held by all three system calls, also while the driver's function runs: it
// is not unloaded in the middle of a message
static Mutex lock;

/* The place of driver, or -1 */
static int find_driver(const DriverHeader *driver) {
    for (int i = 0; i < MAX_DRIVERS; i++) {
        if (drivers[i].header == driver) {
            return i;
        }
    }
    return -1;
}

/* The place of the driver called name, or -1 */
static int find_name(const char *name) {
    for (int i = 0; i < MAX_DRIVERS; i++) {
        if ((drivers[i].header != NULL) && kstrequal(drivers[i].header->name, name)) {
            return i;
        }
    }
    return -1;
}

static void *driver_allocate(const DriverHeader *driver, size_t size) {
    int index = find_driver(driver);
    return (index < 0) ? NULL : allocate_for_task(size, OWNER_DRIVERS + index);
}

static void driver_free(const DriverHeader *driver, void *address) {
    int index = find_driver(driver);
    if (index >= 0) {
        free_for_task(address, OWNER_DRIVERS + index);
    }
}

static int driver_override_console(const DriverHeader *header, CharDevice *device) {
    int index = find_driver(header);
    if ((index < 0) || (device == NULL)) {
        return -EINVAL;
    }
    if (drivers[index].device != NULL) {
        return -EBUSY;
    }
    drivers[index].device = device;
    console_override(console_default(), device);
    return 0;
}

/* Put back what the driver has overridden, if anything. Returns 0, or -EBUSY as console_restore */
static int restore_console(Driver *driver) {
    int result = 0;
    if (driver->device != NULL) {
        result = console_restore(console_default(), driver->device);
        if (result == 0) {
            driver->device = NULL;
        }
    }
    return result;
}

static int driver_restore_console(const DriverHeader *header) {
    int index = find_driver(header);
    return (index < 0) ? -EINVAL : restore_console(&drivers[index]);
}

static void driver_set_interrupt(const DriverHeader *header, InterruptHandler handler) {
    int index = find_driver(header);
    if (index >= 0) {
        drivers[index].interrupt = handler;     // One write to memory: an interrupt sees the old or the new one
    }
}

static int driver_add_input(const DriverHeader *header, const char *characters, int count) {
    return (find_driver(header) < 0) ? -EINVAL : console_add_input(console_default(), characters, count);
}

int driver_interrupt(void) {
    for (int i = 0; i < MAX_DRIVERS; i++) {
        InterruptHandler handler = drivers[i].interrupt;
        if ((handler != NULL) && handler()) {
            return 1;
        }
    }
    return 0;
}

static const KernelFunctions kernel_functions = {
    .allocate = driver_allocate,
    .free = driver_free,
    .override_console = driver_override_console,
    .restore_console = driver_restore_console,
    .set_interrupt = driver_set_interrupt,
    .add_input = driver_add_input
};

/* Free all that the driver at index has, and its place. Nothing may call it any more */
static void remove_driver(int index) {
    restore_console(&drivers[index]);       // If it has not done that itself
    drivers[index].interrupt = NULL;
    drivers[index].header = NULL;
    allocator_free_all(OWNER_DRIVERS + index);
}

/* Load and start the file at path as the driver at index, with lock held */
static int load_at(int index, const char *path) {
    void *start;
    uint32_t size;
    int result = load_file(path, OWNER_DRIVERS + index, &start, &size);
    if (result < 0) {
        return result;
    }
    const DriverHeader *driver = start;
    if ((size < sizeof(DriverHeader)) || (driver->magic != DRIVER_MAGIC) || (driver->version != DRIVER_VERSION)) {
        return -ENOEXEC;
    }
    if (find_name(driver->name) >= 0) {
        return -EEXIST;
    }
    drivers[index].header = driver;    // Before start: it can allocate memory there
    return driver->start(&kernel_functions);
}

/*
 * Put the path of the driver's file, name in DRIVER_DIRECTORY, in path
 * (PATH_SIZE bytes). Returns 0, or -EINVAL if name is not only a name:
 * drivers are not loaded from anywhere else.
 */
static int make_path(char *path, const char *name) {
    if ((name == NULL) || (*name == '\0')) {
        return -EINVAL;
    }
    for (const char *p = name; *p != '\0'; p++) {
        if ((*p == ':') || (*p == '/')) {
            return -EINVAL;
        }
    }
    size_t length = kstrlcpy(path, DRIVER_DIRECTORY, PATH_SIZE);
    if (kstrlcpy(path + length, name, PATH_SIZE - length) >= (PATH_SIZE - length)) {
        return -ENAMETOOLONG;
    }
    return 0;
}

int k_load_device(REG("d1") const char *name) {
    char path[PATH_SIZE];
    int result = make_path(path, name);
    if (result < 0) {
        return result;
    }
    mutex_lock(&lock);
    result = -EAGAIN;
    int index = find_driver(NULL);
    if (index >= 0) {
        result = load_at(index, path);
        if (result < 0) {
            remove_driver(index);
        } else {
            result = 0;
        }
    }
    mutex_unlock(&lock);
    return result;
}

int k_unload_device(REG("d1") const char *name) {
    if (name == NULL) {
        return -EINVAL;
    }
    mutex_lock(&lock);
    int result = -ENXIO;
    int index = find_name(name);
    if (index >= 0) {
        // First: another driver can have overridden this one, and then depends on it
        result = restore_console(&drivers[index]);
        if (result == 0) {
            drivers[index].header->stop();
            remove_driver(index);
        }
    }
    mutex_unlock(&lock);
    return result;
}

int k_control_device(REG("d1") const char *name, REG("a1") void *data, REG("d2") int command) {
    if (name == NULL) {
        return -EINVAL;
    }
    mutex_lock(&lock);
    int index = find_name(name);
    int result = (index < 0) ? -ENXIO : drivers[index].header->control(command, data);
    mutex_unlock(&lock);
    return result;
}
