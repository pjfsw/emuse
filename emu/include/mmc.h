#pragma once

#include "spi.h"
#include "booleanfunc.h"

typedef enum {
    MMC_WAIT_CLOCKS,
    MMC_WAIT_BYTE,
    MMC_WRITE_BYTE,
    MMC_WAIT_COMMAND,
    MMC_AFTER_COMMAND_RESPONSE,
    MMC_READ_SECTOR_TOKEN,
    MMC_READ_SECTOR,
    MMC_READ_SECTOR_CRC,
    MMC_WRITE_SECTOR_START,
    MMC_WRITE_SECTOR_TOKEN,
    MMC_WRITE_SECTOR,
    MMC_WRITE_SECTOR_CRC,
    MMC_WRITE_SECTOR_RESPONSE
} MmcState;

typedef bool (*SectorFunc)(uint32_t sector, uint8_t *buffer, void *userdata);

typedef struct {
    Spi *spi;
    SectorFunc readSectorFunc;
    SectorFunc writeSectorFunc;
    void *sectorFuncUserdata;
    uint8_t sectorBuffer[512];    
    uint64_t command;
    uint32_t writeSector;
    int clocks;
    int commandPtr;
    MmcState state;
    MmcState nextState;
    uint8_t input; 
    uint8_t output;
    uint8_t lastByte;  
    uint8_t expectedCommand; 
    uint8_t responsePtr;
    uint16_t bytesLeft;
    uint16_t delayLeft;         // Bytes still to send before the read data token, or busy after a write
    uint32_t random;            // State of the generator for the varying delays
    uint32_t writeCount;        // Writes so far: every so often one gets a long busy time
    bool initialised;
    bool okResponse;
    bool lastClock;
    bool cardInserted;
} Mmc;

void mmcInit(Mmc *mmc, Spi *spi, SectorFunc readSectorFunc, SectorFunc writeSectorFunc, void *sectorFuncUserdata,
    bool cardInserted);

void mmcClock(void *userdata, int clocks);

uint8_t mmcGetMiso(Mmc *mmc);