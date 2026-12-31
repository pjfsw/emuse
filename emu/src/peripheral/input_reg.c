#include "input_reg.h"

#define IREG_MISO_BIT 7
#define IREG_SNES_BIT 4
#define IREG_GFXIN1_BIT 1
#define IREG_GFXIN0_BIT 0

void iregInit(Ireg *ireg, Mmc *mmc, SnesPad *snesPad, BooleanFunc gfxInput0Func, BooleanFunc gfxInput1Func, void *gfxInputUserdata) {
    ireg->mmc = mmc;
    ireg->snesPad = snesPad;
    ireg->gfxInput0Func = gfxInput0Func;
    ireg->gfxInput1Func = gfxInput1Func;
    ireg->gfxInputUserdata = gfxInputUserdata;
}

static uint8_t readByte(Ireg *ireg) {
    return ((mmcGetMiso(ireg->mmc)) << IREG_MISO_BIT) | (snesPadGetData(ireg->snesPad) << IREG_SNES_BIT) |
        (ireg->gfxInput1Func(ireg->gfxInputUserdata) << IREG_GFXIN1_BIT) | (ireg->gfxInput0Func(ireg->gfxInputUserdata) << IREG_GFXIN0_BIT);
}

uint8_t iregReadByte(void *userdata, uint32_t address) {
    if ((address & 1) == 0) {
        return 0xff;
    }
    return readByte((Ireg *)userdata);
}

uint16_t iregReadWord(void *userdata, uint32_t address) {
    return (uint16_t)readByte((Ireg *)userdata);
}