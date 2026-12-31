#pragma once

#include "emulator/core/IBusDevice.h"
#include <array>
#include <cstdint>

// Flat 64 KB RAM — implements IBusDevice so it can be mounted anywhere in
// the address space via the Bus device map.
class Memory : public IBusDevice {
public:
    static constexpr size_t SIZE = 64 * 1024;

    Memory();

    const char* deviceName() const override { return "RAM"; }
    std::string statusLine() const override { return "64 KB flat RAM"; }

    void    reset() override;
    uint8_t read (uint16_t offset) const override;
    void    write(uint16_t offset, uint8_t value) override;

    // Direct pointer access for ROM loader (bypasses bus routing overhead).
    uint8_t* data() { return data_.data(); }

private:
    std::array<uint8_t, SIZE> data_{};
};

// Part of a Memory mapped at its own address. Bus devices are given offsets
// from the start of their range, so mapping a Memory directly at $A000 would
// alias its $0000; this adds the base back.
class RamWindow : public IBusDevice {
public:
    RamWindow(Memory& ram, uint16_t base) : ram_(ram), base_(base) {}
    const char* deviceName() const override { return "RAM"; }
    void    reset() override {}
    uint8_t read (uint16_t off) const override { return ram_.read(uint16_t(base_ + off)); }
    void    write(uint16_t off, uint8_t v) override { ram_.write(uint16_t(base_ + off), v); }
private:
    Memory&  ram_;
    uint16_t base_;
};
