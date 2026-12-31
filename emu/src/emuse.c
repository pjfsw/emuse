#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include "application.h"
#include "m68k.h"
#include "bus.h"
#include "memory.h"
#include "addressable_latch.h"
#include "uart.h"
#include "mmc.h"
#include "timer.h"
#include "input_reg.h"
#include "snes_pad.h"
#include "sector_storage.h"
#include "file_inject.h"

typedef struct {
    uint32_t cpuFreq;
    char romFile[1024];
    char mmcFile[1024];
    char mmcSaveFile[1024];     // Where the card is written when the emulator exits, "" for nowhere
    bool startRunning;
    bool terminalDetached;
    bool showVga;
    char uploadFile[1024];
} Args;

void readArgs(Args *args, int argc, char *argv[]) {
    memset(args, 0, sizeof(Args));
    //args->cpuFreq = 12000000;
    args->cpuFreq = 14745600;

    int c;
    while ((c = getopt(argc, argv, "z:r:m:w:gdvu:")) != -1) {
        switch(c) {
            case 'z':
                args->cpuFreq = atoi(optarg);
                break;
            case 'r':
                strcpy(args->romFile, optarg);
                break;
            case 'm':
                strcpy(args->mmcFile, optarg);
                break;
            case 'w':
                snprintf(args->mmcSaveFile, sizeof(args->mmcSaveFile), "%s", optarg);
                break;
            case 'g':
                args->startRunning = true;
                break;
            case 'd':
                args->terminalDetached = true;
                break;
            case 'v':
                args->showVga = true;
                break;
            case 'u':
                snprintf(args->uploadFile, sizeof(args->uploadFile), "%s", optarg);
                break;
        }
    }
    printf("Cfg->CPU speed: %d MHz (change with -z <speed>)\n", args->cpuFreq);
    printf("Cfg->ROM file:  \"%s\" (change with -r <romfile>\n", args->romFile);
    printf("Cfg->MMC image: \"%s\" (change with -m <mmcimage>\n", args->mmcFile);
    printf("Cfg->MMC save:  \"%s\" (the card is written there on exit, set with -w <file>)\n", args->mmcSaveFile);
    printf("Cfg->Start:     %s (start running with -g)\n", args->startRunning ? "running" : "paused");
    printf("Cfg->Upload:    \"%s\" (sent with Ctrl+Shift+U, change with -u <file>)\n", args->uploadFile);
    printf("Cfg->Terminal:  %s (start detached with -d, toggle with Ctrl+Shift+D)\n", args->terminalDetached ? "detached" : "attached");
    printf("Cfg->Screen:    %s (start with VGA with -v, toggle with F12)\n", args->showVga ? "VGA" : "terminal");
}

size_t loadFile(const char *filename, void *buffer, size_t maxSize) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        return 0;
    }

    size_t bytesRead = fread(buffer, 1, maxSize, file);

    fclose(file);

    return bytesRead;
}

/* Write size bytes from buffer to filename. Returns false if it could not be written */
static bool saveFile(const char *filename, const void *buffer, size_t size) {
    FILE *file = fopen(filename, "wb");
    if (!file) {
        return false;
    }
    size_t bytesWritten = fwrite(buffer, 1, size, file);
    bool closed = (fclose(file) == 0);
    return closed && (bytesWritten == size);
}

static const uint32_t TIMER_ACK_BASE = 0xa00000;
static const uint32_t UART_BASE = 0xb00000;
static const uint32_t AREG_BASE = 0xd00000;
static const uint32_t GFX_BASE = 0xc00000;

static const uint32_t GFX_MODE_ADDRESS = AREG_BASE + 3;
static const uint32_t TIMER_ACT_ADDRESS = AREG_BASE + 5;
static const uint32_t TIMER_FREQ_ADDRESS = AREG_BASE + 7;
static const uint32_t OVR_ADDRESS = AREG_BASE + 9;
static const uint32_t SNES_ADDRESS = AREG_BASE + 11;
static const uint32_t SPI_CS_ADDRESS = AREG_BASE + 13;
static const uint32_t SPI_MOSI_CLK_ADDRESS = AREG_BASE + 15;

static const uint16_t OVR_BIT_VALUE = 2;

static bool isRomOverlay(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return !(addrLatchGetValue(latch, OVR_ADDRESS) & OVR_BIT_VALUE);
}

static bool isNotRomOverlay(void *userdata) {
    return !isRomOverlay(userdata);
}

static bool isLedActive(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return addrLatchGetValue(latch, SPI_CS_ADDRESS) != 0;
}

static bool getMmcClk(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, SPI_MOSI_CLK_ADDRESS) & 1) == 1;
}

static bool getMmcCs(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return addrLatchGetValue(latch, SPI_CS_ADDRESS) == 1;
}

static bool getMmcSi(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, SPI_MOSI_CLK_ADDRESS) & 2) == 2;
}

static bool getSnesLatch(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, SNES_ADDRESS) & 1) == 1;
}

static bool getSnesClock(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, SNES_ADDRESS) & 2) == 2;
}

static bool isGfxSoundSelected(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, GFX_MODE_ADDRESS) & 1) == 1;
}

static bool isTimerActive(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return (addrLatchGetValue(latch, TIMER_ACT_ADDRESS) & 1) == 1;
}

static int getTimerSetting(void *userdata) {
    AddrLatch *latch = (AddrLatch*)userdata;
    return addrLatchGetValue(latch, TIMER_FREQ_ADDRESS) & 3;
}

int main(int argc, char* argv[]) {
    Args args;
    puts("\n****************************************************");
    puts("** EmuSE (Emulator of Motorola 68000) version 0.1 **");
    puts("** Copyright (C) 2026 Johan Fransson              **");
    puts("****************************************************");
    readArgs(&args, argc, argv);
    Application app = {0};

    Bus bus;
    busInit(&bus);
    M68k cpu;
    RwFunc rwFunc = {
        .rb = busReadByte,
        .rw = busReadWord,
        .wb = busWriteByte,
        .ww = busWriteWord
    };

    m68kInit(&cpu, rwFunc, &bus, busCheckInterrupt, &bus);
    busAddCpu(&bus, m68kClock, &cpu);
    busAddResetFunc(&bus, m68kReset, &cpu);

    Memory rom;
    uint32_t romSize = 0x10000;
    memoryInit(&rom, romSize);
    if (args.romFile[0] == 0) {
        fprintf(stderr, "Error no ROM file specified! ( Use -r <rom path> )\n");
        return 1;
    }
    size_t romFileSize = loadFile(args.romFile, rom.data, rom.size);
    if (romFileSize > 0) {
        printf("Loading ROM file \"%s\" (%d bytes)\n", args.romFile, (uint32_t)romFileSize);
    } else {
        fprintf(stderr, "ROM file empty or not found: \"%s\"\n", args.romFile);
        return 1;
    }

    uint32_t mmcCapacity = 64 * 1024 * 1024;
    SectorStorage storage;
    bool cardInserted = false;
    sectorStorageInit(&storage, mmcCapacity);

    if (strlen(args.mmcFile) > 0) {
        printf("Loading MMC file \"%s\"\n", args.mmcFile);
        loadFile(args.mmcFile, storage.data, mmcCapacity);
        // Not edit: the root EDIT.EXE is now the kernel build, the legacy one is
        // in legacy/ (sdcard/card_files.txt), and injection only looks in the root
        inject_file(storage.data, "build/blinker.exe");
        inject_file(storage.data, "build/system.bin");
        inject_file(storage.data, "build/shell.exe");
        inject_file(storage.data, "build/kernel/kernel.exe");
        inject_file(storage.data, "build/basic68k.exe");
        cardInserted = true;
    }

    ReadWriteMappingKey mappingKey;
    memset(&mappingKey, 0, sizeof(ReadWriteMappingKey));

    const uint32_t uartFreq = 1843200;
    Uart *uart = uartCreate(args.cpuFreq, uartFreq);
    if (uart == NULL) {
        fprintf(stderr, "Failed to initialize UART\n");
        return 1;
    }
    

    mappingKey.start = UART_BASE;
    mappingKey.end = UART_BASE + 0x100000;
    mappingKey.userdata = uart;
    busAddResetFunc(&bus, uartReset, uart);
    busAddClockFunc(&bus, uartClock, uart);
    busAddWriteFunc(&bus, uartWriteByte, uartWriteWord, mappingKey);
    busAddReadFunc(&bus, uartReadByte, uartReadWord, mappingKey);
    busAddInterruptFunc(&bus, 5, uartIsInterrupt, uart);

    AddrLatch outReg;
    addrLatchInit(&outReg, 2);

    mappingKey.start = AREG_BASE;
    mappingKey.end = AREG_BASE + 0x100000;
    mappingKey.userdata = &outReg;
    busAddResetFunc(&bus, addrLatchReset, &outReg);
    busAddWriteFunc(&bus, addrLatchWriteByte, addrLatchWriteWord, mappingKey);

    mappingKey.start = 0xf00000;
    mappingKey.end = 0x1000000;
    mappingKey.userdata = &rom;
    busAddReadFunc(&bus, memoryReadByte, memoryReadWord, mappingKey);

    mappingKey.start = 0x000000;
    mappingKey.end =   0x100000;
    mappingKey.userdata = &rom;
    mappingKey.conditionFunc = isRomOverlay;
    mappingKey.conditionFuncUserdata = &outReg;
    busAddReadFunc(&bus, memoryReadByte, memoryReadWord, mappingKey);
   
    Memory ram;
    uint32_t ramSize = 1048576;
    memoryInit(&ram, ramSize);

    mappingKey.start = 0x000000;
    mappingKey.end =   0x100000;
    mappingKey.userdata = &ram;
    mappingKey.conditionFunc = isNotRomOverlay;
    mappingKey.conditionFuncUserdata = &outReg;
    busAddReadFunc(&bus, memoryReadByte, memoryReadWord, mappingKey);
    busAddWriteFunc(&bus, memoryWriteByte, memoryWriteWord, mappingKey);

    Spi spi;
    spiInit(&spi, getMmcCs, getMmcSi, getMmcClk, &outReg);
    Mmc mmc;
    mmcInit(&mmc, &spi, sectorStorageReadSector, sectorStorageWriteSector, &storage, cardInserted);
    busAddClockFunc(&bus, mmcClock, &mmc);
    
    SnesPad snesPad;
    snesPadInit(&snesPad, getSnesLatch, getSnesClock, &outReg);
    busAddClockFunc(&bus, snesPadClock, &snesPad);

    Vga vga;

    Ireg ireg;
    iregInit(&ireg, &mmc, &snesPad, vgaGetGfxInput0, vgaGetGfxInput1, &vga);
    mappingKey.start = 0xe00000;
    mappingKey.end = 0xf00000;
    mappingKey.userdata = &ireg;
    mappingKey.conditionFunc = NULL;
    mappingKey.conditionFuncUserdata = NULL;
    busAddReadFunc(&bus, iregReadByte, iregReadWord, mappingKey);

    mappingKey.start = GFX_BASE;
    mappingKey.end = GFX_BASE + 0x100000;
    mappingKey.userdata = &vga;
    busAddWriteFunc(&bus, vgaWriteByte, vgaWriteWord, mappingKey);
    busAddInterruptFunc(&bus, 4, vgaIsInterrupt, &vga);

    Timer timer;
    timerInit(&timer, args.cpuFreq, isTimerActive, &outReg, getTimerSetting, &outReg);
    mappingKey.start = TIMER_ACK_BASE;
    mappingKey.end = TIMER_ACK_BASE + 0x100000;
    mappingKey.userdata = &timer;
    mappingKey.conditionFunc = NULL;
    mappingKey.conditionFuncUserdata = NULL;
    busAddReadFunc(&bus, timerReadByte, timerReadWord, mappingKey);
    busAddWriteFunc(&bus, timerWriteByte, timerWriteWord, mappingKey);
    busAddClockFunc(&bus, timerClock, &timer);
    busAddInterruptFunc(&bus, 3, timerIsInterrupt, &timer);    

    const int sampleFreq = 48000;
    const int videoFreq = 25175000;
    if (!appInit(&app, &cpu.cpu, &vga, busClock, &bus, busReset, &bus, args.cpuFreq, videoFreq, sampleFreq, isLedActive, &outReg, &snesPad)) {
        return 1;
    }
    vgaSetSoundSelectedFunc(&vga, isGfxSoundSelected, &outReg);
    appSetTerminalAttached(&app, !args.terminalDetached);
    appSetShowTerminal(&app, !args.showVga);
    appSetUploadFile(&app, args.uploadFile[0] ? args.uploadFile : NULL);
    appSetUart(&app, uart);
    if (args.startRunning) {
        appResume(&app);
    }
    appRun(&app);
    appDestroy(&app);
    if (strlen(args.mmcSaveFile) > 0) {
        // The whole card as the emulated machine left it: check it with fsck.fat, mtools...
        if (saveFile(args.mmcSaveFile, storage.data, storage.capacity)) {
            printf("Saved MMC card to \"%s\"\n", args.mmcSaveFile);
        } else {
            fprintf(stderr, "Failed to save MMC card to \"%s\"\n", args.mmcSaveFile);
        }
    }
    sectorStorageFree(&storage);
    return 0;
}