#include "emulator/devices/C64IOSpace.h"

uint8_t C64IOSpace::read(uint16_t offset) const {
    if      (offset < 0x400) return vic_  ? vic_ ->read(offset & 0x3F)  : 0xFF;
    else if (offset < 0x800) return sid_  ? sid_ ->read(offset & 0x1F)  : 0xFF;
    else if (offset < 0xC00) return vic_ ? vic_->readColorRam(offset - 0x800) : 0xFF;
    else if (offset < 0xD00) return cia1_ ? cia1_->read(offset & 0x0F)  : 0xFF;
    else if (offset < 0xE00) return cia2_ ? cia2_->read(offset & 0x0F)  : 0xFF;
    else if (offset < 0xF00) {
        // IO1 ($DE00–$DEFF): re-arms Epyx capacitor; returns $00
        if (cart_) cart_->triggerIO1Read();
        return 0x00;
    }
    else if (offset < 0x1000) {
        // IO2 ($DF00–$DFFF): mirrors last 256 bytes of Epyx ROM
        if (cart_) return cart_->readIO2(static_cast<uint8_t>(offset & 0xFF));
    }
    return 0xFF;
}

uint8_t C64IOSpace::peek(uint16_t offset) const {
    if      (offset < 0x400) return vic_  ? vic_ ->peek(offset & 0x3F) : 0xFF;
    else if (offset < 0xC00) return read(offset);          // SID and colour RAM: no side effects
    else if (offset < 0xD00) return cia1_ ? cia1_->peek(offset & 0x0F) : 0xFF;
    else if (offset < 0xE00) return cia2_ ? cia2_->peek(offset & 0x0F) : 0xFF;
    else if (offset < 0xF00) return 0x00;
    return cart_ ? cart_->readIO2(static_cast<uint8_t>(offset & 0xFF)) : 0xFF;
}

void C64IOSpace::write(uint16_t offset, uint8_t value) {
    if      (offset < 0x400) { if (vic_)  vic_ ->write(offset & 0x3F,  value); }
    else if (offset < 0x800) { if (sid_)  sid_ ->write(offset & 0x1F,  value); }
    else if (offset < 0xC00) { if (vic_) vic_->writeColorRam(offset - 0x800, value); }
    else if (offset < 0xD00) { if (cia1_) cia1_->write(offset & 0x0F,  value); }
    else if (offset < 0xE00) { if (cia2_) cia2_->write(offset & 0x0F,  value); }
}
