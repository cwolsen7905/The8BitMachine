#include "emulator/cpu/CPU6510.h"

CPU6510::CPU6510() {
    buildNMOSTable();
    addIllegalOpcodes();
    nmosBug_ = true;
}

void CPU6510::reset() {
    ioDir_  = 0x2F;
    ioData_ = 0x37;
    // Fire banking callback BEFORE reading the reset vector so that
    // SwitchableRegions (e.g. KERNAL at $E000) are in the correct state
    // when CPU6502Base::reset() reads $FFFC/$FFFD.
    if (onIOWrite) onIOWrite(ioData_, ioDir_);
    CPU6502Base::reset();
}

uint8_t CPU6510::busRead(uint16_t addr) {
    if (addr == 0x0000) return ioDir_;
    if (addr == 0x0001) {
        // Outputs read back the latch; inputs float to the pull-ups
        // (LORAM, HIRAM, CHAREN and the cassette sense line).
        return static_cast<uint8_t>((ioData_ & ioDir_) | (0x17 & ~ioDir_));
    }
    return CPU6502Base::busRead(addr);
}

void CPU6510::busWrite(uint16_t addr, uint8_t val) {
    if (addr == 0x0000) {
        ioDir_ = val;
        if (onIOWrite) onIOWrite(ioData_, ioDir_);
        return;
    }
    if (addr == 0x0001) {
        ioData_ = val;
        if (onIOWrite) onIOWrite(ioData_, ioDir_);
        return;
    }
    CPU6502Base::busWrite(addr, val);
}
