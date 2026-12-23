#include "move.h"
#include "sourcedest.h"
#include "sr.h"

// Work out the address of ea again from the registers as they are now
static void updateAddress(M68kRegisters *registers, EffectiveAddress *ea) {
    if ((ea->mode == AM_ADDRESS) || (ea->mode == AM_ADDRESS_POST_INC)) {
        ea->address = registers->a[ea->xn];
    } else if (ea->mode == AM_ADDR_DISP) {
        ea->address = registers->a[ea->xn] + (int32_t)ea->displacement;
    } else if (ea->mode == AM_ADDR_INDEX) {
        uint32_t index = ea->addrRegDisp ? registers->a[ea->dispReg] : registers->d[ea->dispReg];
        if (!ea->longRegDisp) {
            index = (int32_t)(int16_t)(index & 0xffff);
        }
        ea->address = registers->a[ea->xn] + (int32_t)ea->displacement + index;
    }
}

static int executeMove(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t value;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &value);
    if (cycleCount < 0) {
        return -1;
    }
    if ((di->src.mode == AM_ADDRESS_POST_INC) || (di->src.mode == AM_ADDRESS_PRE_DEC)) {
        // The CPU works out the destination after the read, which may have changed
        // the register it uses: MOVE.L (SP)+,4(SP)
        updateAddress(registers, &di->dst);
    }
    if (!isTargetAddressRegister(di)) {
        setFlag(registers, SR_FLAGS_C, 0);
        setFlag(registers, SR_FLAGS_V, 0);
    }
    cycleCount += writeDest(di, registers, rwFunc, readWriteUserdata, value);
    return cycleCount;
}

int decodeMove(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
    di->execFunc = executeMove;
    di->mnemonic = "MOVE";
    //  move.x
    uint16_t size = (opcode >> 12);
    if (size == 1) {
        size = IS_BYTE;
    } else if (size == 3) {
        size = IS_WORD;
    } else if (size == 2) {
        size = IS_LONG;
    }
    di->size = size;
    uint16_t srcMode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t dstMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;
    int eaCycles = getEffectiveAddress(registers, srcMode, srcReg, size, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return 0;
    }
    int cycles = eaCycles;

    eaCycles = getEffectiveAddress(registers, dstMode, dstReg, size, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    cycles += eaCycles;
    return cycles;
}

int decodeMoveq(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
    di->execFunc = executeMove;
    di->mnemonic = "MOVEQ";
    uint16_t dstReg = (opcode >> 9) & 7;
    di->size = IS_LONG;
    di->src.mode = AM_EXT;
    di->src.xn = AM_EXT_IMMEDIATE;
    di->src.immediate = (int32_t)(int8_t)(opcode);
    int eaCycles = getEffectiveAddress(registers, AM_DREG, dstReg, IS_LONG, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    return eaCycles;
}

static int executeMoveToSr(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    if (!getFlag(registers, SR_FLAGS_S)) {
        di->exception = VECTOR_PRIVILEGE_VIOLATION;    // Before the source operand is read
        return 0;
    }
    uint32_t value;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &value);
    if (cycleCount < 0) {
        return -1;
    }
    setSr(registers, value);
    return cycleCount + 12;
}

int decodeMoveToSr(uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
    di->execFunc = executeMoveToSr;
    di->mnemonic = "MOVE";
    uint16_t srcMode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    di->size = IS_WORD;
    int eaCycles = getEffectiveAddress(registers, srcMode, srcReg, IS_WORD, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    return eaCycles;
}

static int executeMoveFromSr(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t value;

    // MOVE from SR does not affect the condition codes
    int cycleCount = writeDestNoFlags(di, registers, rwFunc, readWriteUserdata, registers->sr);
    if (cycleCount < 0) {
        return -1;
    }
    return cycleCount + 12;
}


int decodeMoveFromSr(uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
    di->execFunc = executeMoveFromSr;
    di->mnemonic = "MOVE";

    uint16_t dstMode = (opcode >> 3) & 7;
    uint16_t dstReg = opcode & 7;    
    di->size = IS_WORD;

    int eaCycles = getEffectiveAddress(registers, dstMode, dstReg, IS_WORD, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    return eaCycles;
}
// Opcode bit 3: 0 = MOVE An,USP, 1 = MOVE USP,An
#define MOVE_USP_TO_AREG 0x0008

static int executeMoveUsp(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    if (!getFlag(registers, SR_FLAGS_S)) {
        di->exception = VECTOR_PRIVILEGE_VIOLATION;
        return 0;
    }
    // In supervisor mode a7 is the supervisor stack pointer, the user
    // stack pointer is kept in registers->usp
    if (di->opcode & MOVE_USP_TO_AREG) {
        registers->a[di->dst.xn] = registers->usp;
    } else {
        registers->usp = registers->a[di->src.xn];
    }
    return 0; // 4 cycles, already accounted for in instruction fetch
}

int decodeMoveUsp(uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->execFunc = executeMoveUsp;
    di->mnemonic = "MOVE";
    di->size = IS_LONG;
    if (opcode & MOVE_USP_TO_AREG) {
        di->dst.mode = AM_AREG;
        di->dst.xn = opcode & 7;
    } else {
        di->src.mode = AM_AREG;
        di->src.xn = opcode & 7;
    }
    return 0;
}
