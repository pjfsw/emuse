#pragma once

#include <stdint.h>
#include "booleanfunc.h"
#include "mmc.h"
#include "snes_pad.h"

typedef struct {
    Mmc *mmc;
    SnesPad *snesPad;
    BooleanFunc gfxInput0Func;
    BooleanFunc gfxInput1Func;
    void *gfxInputUserdata;
} Ireg;

void iregInit(Ireg *ireg, Mmc *mmc, SnesPad *snesPad, BooleanFunc gfxInput0Func, BooleanFunc gfxInput1Func, void *gfxInputUserdata);

uint8_t iregReadByte(void *userdata, uint32_t address);

uint16_t iregReadWord(void *userdata, uint32_t address);