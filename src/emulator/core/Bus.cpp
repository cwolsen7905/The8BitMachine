#include "emulator/core/Bus.h"
#include <algorithm>

// ---------------------------------------------------------------------------
// Device management
// ---------------------------------------------------------------------------

void Bus::addDevice(uint16_t start, uint16_t end,
                    IBusDevice* device, const std::string& label) {
    devices_.push_back({ start, end, device, label });
}

void Bus::removeDevice(IBusDevice* device) {
    devices_.erase(
        std::remove_if(devices_.begin(), devices_.end(),
            [device](const DeviceEntry& e){ return e.device == device; }),
        devices_.end());
}

void Bus::removeAt(size_t index) {
    if (index < devices_.size())
        devices_.erase(devices_.begin() + static_cast<ptrdiff_t>(index));
}

void Bus::modifyAt(size_t index, uint16_t newStart, uint16_t newEnd) {
    if (index < devices_.size()) {
        devices_[index].start = newStart;
        devices_[index].end   = newEnd;
    }
}

void Bus::sortByAddress() {
    std::stable_sort(devices_.begin(), devices_.end(),
        [](const DeviceEntry& a, const DeviceEntry& b) {
            return a.start < b.start;
        });
}

void Bus::moveEntry(size_t from, size_t to) {
    if (from == to || from >= devices_.size() || to >= devices_.size()) return;
    DeviceEntry entry = std::move(devices_[from]);
    devices_.erase(devices_.begin() + static_cast<ptrdiff_t>(from));
    devices_.insert(devices_.begin() + static_cast<ptrdiff_t>(to), std::move(entry));
}

void Bus::clearDevices() {
    devices_.clear();
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void Bus::reset() {
    for (auto& e : devices_)
        if (e.device) e.device->reset();
}

void Bus::clock() {
    for (auto& e : devices_)
        if (e.device && noAutoClk_.find(e.device) == noAutoClk_.end())
            e.device->clock();
}

// ---------------------------------------------------------------------------
// Read / write.  A null device is the CHAR_OUT sentinel: a write-only port.
// ---------------------------------------------------------------------------

uint8_t Bus::read(uint16_t addr) const {
    for (const auto& e : devices_) {
        if (addr < e.start || addr > e.end) continue;
        if (!e.device) {
            if (addr == CHAR_OUT_ADDR) return 0xFF;
            continue;
        }
        const uint8_t val = e.device->read(static_cast<uint16_t>(addr - e.start));
        if (onAccess) onAccess(addr, false);
        return val;
    }
    return 0xFF;  // open bus
}

uint8_t Bus::peek(uint16_t addr) const {
    for (const auto& e : devices_) {
        if (addr < e.start || addr > e.end) continue;
        if (!e.device) {
            if (addr == CHAR_OUT_ADDR) return 0xFF;
            continue;
        }
        return e.device->peek(static_cast<uint16_t>(addr - e.start));
    }
    return 0xFF;
}

void Bus::write(uint16_t addr, uint8_t value) {
    for (auto& e : devices_) {
        if (addr < e.start || addr > e.end) continue;
        if (!e.device) {
            if (addr == CHAR_OUT_ADDR) {
                if (onCharOut) onCharOut(value);
                return;
            }
            continue;
        }
        e.device->write(static_cast<uint16_t>(addr - e.start), value);
        if (onAccess) onAccess(addr, true);
        return;
    }
    // Unmatched write — silently dropped (open bus)
}
