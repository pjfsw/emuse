#include "alu.h"
#include "sourcedest.h"

static void setAddFlags(uint64_t result, uint16_t size, M68kRegisters *regs) {
    uint64_t realResult;
    if (size == IS_BYTE) {
        realResult = (uint8_t)result;
    } else if (size == IS_WORD) {
        realResult = (uint16_t)result;
    } else {
        realResult = (uint32_t)result;
    }
    bool carry = (uint64_t)result != (uint64_t)realResult;
    setFlag(regs, SR_FLAGS_C, carry);
    setFlag(regs, SR_FLAGS_X, carry);
}

static void setOverflow(uint64_t a, uint64_t b, uint64_t result, uint16_t size, M68kRegisters *regs) {
    uint32_t sign = (size == IS_BYTE) ? 0x80 : ((size == IS_WORD) ? 0x8000 : 0x80000000u);
    bool overflow = (~(a ^ b) & (a ^ (uint32_t)result) & sign) != 0;
    setFlag(regs, SR_FLAGS_V, overflow);    
}

static uint32_t aluSub(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint32_t mask;
    if (size == IS_BYTE) {
        mask = 0xff;
    } else if (size == IS_WORD) {
        mask = 0xffff;
    } else {
        mask = 0xffffffff;
    }
    a &= mask;
    b &= mask;
    uint64_t result = (uint64_t)((uint64_t)b - (uint64_t)a);    
    uint64_t realResult;
    uint32_t signMask;
    if (size == IS_BYTE) {

        realResult = (uint8_t)result;
        signMask = 0x80;
    } else if (size == IS_WORD) {
        realResult = (uint16_t)result;
        signMask = 0x8000;
    } else {
        realResult = (uint32_t)result;
        signMask = 0x80000000;
    }
    bool carry = (uint64_t)result != (uint64_t)realResult;
    setFlag(regs, SR_FLAGS_C, carry);
    setFlag(regs, SR_FLAGS_X, carry); // SHOULD NOT BE SET BY CMP
    setFlag(regs, SR_FLAGS_Z, realResult == 0);
    setFlag(regs, SR_FLAGS_N, (realResult & signMask) != 0);
    bool signA = (a & signMask) != 0;
    bool signB = (b & signMask) != 0;
    bool signR = (realResult & signMask) != 0;    
    setFlag(regs, SR_FLAGS_V, (signB != signA) && (signR != signB));
    //printf("%lx %lx %d %x\n", result, realResult, carry, regs->sr);
    return (uint32_t)result;
}

static int executeCmp(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t src;
    uint32_t dst;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &src);
    if (cycleCount < 0) {
        return -1;
    }
    int destCycleCount = readSource(di, registers, &di->dst, rwFunc, readWriteUserdata, &dst);
    if (destCycleCount < 0) {
        return -1;
    }
    cycleCount += destCycleCount;
    bool saveX = getFlag(registers, SR_FLAGS_X); // Ugly hack since X is unaffected by CMP
    dst = di->aluFunc(src,dst, di->size, registers);
    setFlag(registers, SR_FLAGS_X, saveX);
    return cycleCount;
}

// CMPM (Ay)+,(Ax)+
static int executeCmpm(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t src;
    uint32_t dst;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &src);
    if (cycleCount < 0) {
        return -1;
    }
    // Only now: if Ax is the same register as Ay, it has just been incremented
    di->dst.address = registers->a[di->dst.xn];
    int destCycleCount = readSource(di, registers, &di->dst, rwFunc, readWriteUserdata, &dst);
    if (destCycleCount < 0) {
        return -1;
    }
    bool saveX = getFlag(registers, SR_FLAGS_X); // X is unaffected, as for CMP
    di->aluFunc(src, dst, di->size, registers);
    setFlag(registers, SR_FLAGS_X, saveX);
    return cycleCount + destCycleCount;
}

static uint32_t aluAnd(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint64_t result = (uint64_t)((uint64_t)a & (uint64_t)b);    
    setFlag(regs, SR_FLAGS_V, false);
    setFlag(regs, SR_FLAGS_C, false);
    return (uint32_t)result;
}

static uint32_t aluOr(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint64_t result = (uint64_t)((uint64_t)a | (uint64_t)b);    
    setFlag(regs, SR_FLAGS_V, false);
    setFlag(regs, SR_FLAGS_C, false);
    return (uint32_t)result;
}

static uint32_t aluEor(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint64_t result = (uint64_t)((uint64_t)a ^ (uint64_t)b);    
    setFlag(regs, SR_FLAGS_V, false);
    setFlag(regs, SR_FLAGS_C, false);
    return (uint32_t)result;
}

static uint32_t aluAdd(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint32_t mask = (size == IS_BYTE)? 0xff : ((size == IS_WORD) ? 0xffff : 0xffffffff);
    uint64_t maskedA = (uint64_t)(a & mask);
    uint64_t maskedB = (uint64_t)(b & mask); 
    uint64_t result = maskedA + maskedB;
    setAddFlags(result, size, regs);
    setOverflow(maskedA, maskedB, result, size, regs);
    return (uint32_t)result;
}

static uint32_t aluAddx(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint32_t mask = (size == IS_BYTE)? 0xff : ((size == IS_WORD) ? 0xffff : 0xffffffff);

    uint64_t x = getFlag(regs, SR_FLAGS_X) ? 1 : 0;
    uint64_t maskedA = (uint64_t)(a & mask);
    uint64_t maskedB = (uint64_t)(b & mask); 
    uint64_t result =  maskedA + maskedB + x;    
    setAddFlags(result, size, regs);
    setOverflow(maskedA, maskedB, result, size, regs);
    return (uint32_t)result;
}

static uint32_t aluSubx(uint32_t a, uint32_t b, uint16_t size, M68kRegisters *regs) {
    uint32_t mask = (size == IS_BYTE)? 0xff : ((size == IS_WORD) ? 0xffff : 0xffffffff);
    uint32_t signMask = (size == IS_BYTE) ? 0x80 : ((size == IS_WORD) ? 0x8000 : 0x80000000u);

    uint64_t x = getFlag(regs, SR_FLAGS_X) ? 1 : 0;
    uint64_t maskedA = (uint64_t)(a & mask);
    uint64_t maskedB = (uint64_t)(b & mask);
    uint64_t result = maskedB - maskedA - x;
    uint64_t realResult = result & mask;
    bool carry = result != realResult;
    setFlag(regs, SR_FLAGS_C, carry);
    setFlag(regs, SR_FLAGS_X, carry);
    bool signA = (maskedA & signMask) != 0;
    bool signB = (maskedB & signMask) != 0;
    bool signR = (realResult & signMask) != 0;
    setFlag(regs, SR_FLAGS_V, (signB != signA) && (signR != signB));
    return (uint32_t)result;
}

static int executeAlu(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t src;
    uint32_t dst;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &src);
    if (cycleCount < 0) {
        return -1;
    }
    int destCycleCount = readSource(di, registers, &di->dst, rwFunc, readWriteUserdata, &dst);
    if (destCycleCount < 0) {
        return -1;
    }
    cycleCount += destCycleCount;
    bool oldZ = getFlag(registers, SR_FLAGS_Z);    
    dst = di->aluFunc(src,dst, di->size, registers);
    int writeCycleCount = writeDest(di, registers, rwFunc, readWriteUserdata, dst);
    if (writeCycleCount < 0) {
        return -1;        
    }
    if (di->aluFunc == aluAddx || di->aluFunc == aluSubx) {
        uint32_t mask = (di->size == IS_BYTE)? 0xff : ((di->size == IS_WORD) ? 0xffff : 0xffffffff);
        bool resultZero = (dst & mask) == 0;
        setFlag(registers, SR_FLAGS_Z, oldZ && resultZero);
    }    
    cycleCount += writeCycleCount;
    return cycleCount;
}


int decodeAddx(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ADDX";
    di->execFunc = executeAlu;
    di->aluFunc = aluAdd;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t opMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;
    uint16_t size = opMode & 3;
    di->size = size;
    di->mnemonic = "ADDX";
    di->aluFunc = aluAddx;
    int eaCycles = 0;
    if (mode == 0) {  // Dn,Dn
        di->src.mode = AM_DREG;
        di->src.xn = srcReg;
        di->dst.mode = AM_DREG;
        di->dst.xn = dstReg;
    } else {       // ( -(An),-(An)
        return -1;  // TODO
    }
    return eaCycles;
}

int decodeSubx(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "SUBX";
    di->execFunc = executeAlu;
    di->aluFunc = aluSubx;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t opMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;
    uint16_t size = opMode & 3;
    di->size = size;
    int eaCycles = 0;
    if (mode == 0) {  // Dn,Dn
        di->src.mode = AM_DREG;
        di->src.xn = srcReg;
        di->dst.mode = AM_DREG;
        di->dst.xn = dstReg;
    } else {       // ( -(An),-(An)
        return -1;  // TODO
    }
    return eaCycles;
}

// ABCD: add two bytes with two decimal digits each, and X
static int executeAbcd(DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    uint32_t src;
    uint32_t dst;
    int cycleCount = readSource(di, registers, &di->src, rwFunc, readWriteUserdata, &src);
    if (cycleCount < 0) {
        return -1;
    }
    int destCycleCount = readSource(di, registers, &di->dst, rwFunc, readWriteUserdata, &dst);
    if (destCycleCount < 0) {
        return -1;
    }

    // The low digits first, with a carry of 16 into the high ones
    uint32_t result = (src & 0x0f) + (dst & 0x0f) + (getFlag(registers, SR_FLAGS_X) ? 1 : 0);
    if (result > 9) {
        result += 6;
    }
    result += (src & 0xf0) + (dst & 0xf0);
    bool carry = result > 0x99;
    if (carry) {
        result += 0x60;
    }
    result &= 0xff;
    setFlag(registers, SR_FLAGS_C, carry);
    setFlag(registers, SR_FLAGS_X, carry);
    if (result != 0) {
        setFlag(registers, SR_FLAGS_Z, false); // Otherwise unchanged, as for ADDX. N and V are undefined
    }

    int writeCycleCount = writeDestNoFlags(di, registers, rwFunc, readWriteUserdata, result);
    if (writeCycleCount < 0) {
        return -1;
    }
    return 2 + cycleCount + destCycleCount + writeCycleCount;
}

int decodeAbcd(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ABCD";
    di->execFunc = executeAbcd;
    di->size = IS_BYTE;
    // Dy,Dx or -(Ay),-(Ax)
    di->src.mode = (opcode & 8) ? AM_ADDRESS_PRE_DEC : AM_DREG;
    di->src.xn = opcode & 7;
    di->dst.mode = di->src.mode;
    di->dst.xn = (opcode >> 9) & 7;
    return 0;
}

int decodeAddqSubq(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;

    uint16_t size = (opcode >> 6) & 3;
    uint16_t dstMode = (opcode >> 3) & 7;
    uint16_t dstReg = opcode & 7;
    uint16_t isSub = (opcode >> 8) & 1;
    uint16_t data = ((opcode >> 9) & 7);

    if (dstMode == AM_AREG) {
        if (size == IS_BYTE) {
            return -1;    // illegal instruction
        }
        size = IS_LONG;
    }

    if (data == 0) {
        data = 8;
    }
    int eaCycles = getEffectiveAddress(registers, dstMode, dstReg, size, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    di->src.immediate = (uint32_t)data;
    di->src.mode = AM_EXT;
    di->src.xn = AM_EXT_IMMEDIATE;
    di->size = size;
    di->execFunc = executeAlu;
    if (isSub) {
        di->mnemonic = "SUBQ";
        di->aluFunc = aluSub;
    } else {
        di->mnemonic = "ADDQ";
        di->aluFunc = aluAdd;
    }
    return eaCycles;
}


int decodeCmp(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;

    di->execFunc = executeCmp;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t opMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;
    // CMP.x
    di->mnemonic = "CMP";
    uint16_t size = opMode & 3;
    di->size = size;
    int eaCycles = getEffectiveAddress(registers, mode, srcReg, size, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    di->dst.mode = AM_DREG;
    di->dst.xn = dstReg;
    di->aluFunc = aluSub;
    int cycles = eaCycles;
    if (di->size == IS_LONG) {
        cycles += 2;
    }
    return cycles;
}

int decodeCmpa(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;

    di->execFunc = executeCmp;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t opMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;

    di->mnemonic = "CMPA";
    if (opMode == 3) {
        di->size = IS_WORD;
    } else {
        di->size = IS_LONG;
    }
    int eaCycles = getEffectiveAddress(registers, mode, srcReg, di->size, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    di->dst.mode = AM_AREG;
    di->dst.xn = dstReg;
    di->aluFunc = aluSub;
    int cycles = 2;
    cycles += eaCycles;
    return cycles;
}

int decodeCmpm(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;

    di->execFunc = executeCmpm;
    uint16_t srcReg = opcode & 7;
    uint16_t dstReg = (opcode >> 9) & 7;
    uint16_t size = (opcode >> 6) & 3;
    di->mnemonic = "CMPM";
    di->size = size;
    di->aluFunc = aluSub;
    int cycles = getEffectiveAddress(registers, AM_ADDRESS_POST_INC, srcReg, size, &di->src, readWordFunc, readWriteUserdata);
    cycles += getEffectiveAddress(registers, AM_ADDRESS_POST_INC, dstReg, size, &di->dst, readWordFunc, readWriteUserdata);
    return cycles;
}

int decodeCmpi(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
    int cycles = 0;

    di->execFunc = executeCmp;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t dstReg = opcode & 7;
    di->mnemonic = "CMPI";
    uint16_t size = (opcode >> 6) & 3;
    di->size = size;

    di->src.mode = AM_EXT;
    di->src.xn = AM_EXT_IMMEDIATE;
    di->aluFunc = aluSub;
    int eaCycles = getEffectiveAddress(registers, AM_EXT, AM_EXT_IMMEDIATE, di->size, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    cycles += eaCycles;

    eaCycles = getEffectiveAddress(registers, mode, dstReg, di->size, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    cycles += eaCycles;
    return cycles;
}


static int decodeAluImmediate(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;

    di->execFunc = executeAlu;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t xn = opcode & 7;
    uint16_t size = (opcode >> 6) & 3;

    di->size = size;

    int eaCycles2 = getEffectiveAddress(registers, AM_EXT, AM_EXT_IMMEDIATE, size, &di->src, readWordFunc, readWriteUserdata);
    if (eaCycles2 < 0) {
        return -1;
    }


    int eaCycles = getEffectiveAddress(registers, mode, xn, size, &di->dst, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }

    return eaCycles + eaCycles2;
}

static int decodeAlu(
        uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    ReadWordFunc readWordFunc = rwFunc->rw;
       
    int cycles = 0;
    di->execFunc = executeAlu;
    uint16_t mode = (opcode >> 3) & 7;
    uint16_t srcReg = opcode & 7;
    uint16_t opMode = (opcode >> 6) & 7;
    uint16_t dstReg = (opcode >> 9) & 7;

    // Byte = 00, Word = 01, Long = 10
    uint16_t size = opMode & 3;
    di->size = size;
    EffectiveAddress ea;
    int eaCycles = getEffectiveAddress(registers, mode, srcReg, size, &ea, readWordFunc, readWriteUserdata);
    if (eaCycles < 0) {
        return -1;
    }
    EffectiveAddress dr = {.mode = AM_DREG, .xn = dstReg};
    uint16_t direction = opMode >> 2;
    if (!direction) {  // Dn + EA => Dn
        di->src = ea;
        di->dst = dr;
    } else {  // EA + Dn => EA
        di->src = dr;
        di->dst = ea;
    }
    if (di->size == IS_LONG) {
        cycles += 2;
    }
    cycles += eaCycles;
    return cycles;
}

int decodeAdd(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ADD";
    di->aluFunc = aluAdd;

    return decodeAlu(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeSub(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "SUB";
    di->aluFunc = aluSub;

    return decodeAlu(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeAnd(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "AND";
    di->aluFunc = aluAnd;

    return decodeAlu(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeAndi(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ANDI";
    di->aluFunc = aluAnd;

    return decodeAluImmediate(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeOr(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "OR";
    di->aluFunc = aluOr;

    return decodeAlu(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeOri(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ORI";
    di->aluFunc = aluOr;

    return decodeAluImmediate(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeEor(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "EOR";
    di->aluFunc = aluEor;

    return decodeAlu(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeEori(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "EORI";
    di->aluFunc = aluEor;
    return decodeAluImmediate(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeAddi(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "ADDI";
    di->aluFunc = aluAdd;

    return decodeAluImmediate(opcode, di, registers, rwFunc, readWriteUserdata);
}

int decodeSubi(
    uint16_t opcode, DecodedInstruction *di, M68kRegisters *registers, RwFunc *rwFunc, void *readWriteUserdata) {
    di->mnemonic = "SUBI";
    di->aluFunc = aluSub;

    return decodeAluImmediate(opcode, di, registers, rwFunc, readWriteUserdata);
}
