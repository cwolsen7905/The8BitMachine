#pragma once

#include "emulator/core/IIECDevice.h"
#include "emulator/core/IHasPanel.h"
#include "emulator/core/IPeripheral.h"
#include "emulator/devices/D64Image.h"
#include "emulator/devices/T64Image.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class Memory;

// ---------------------------------------------------------------------------
// Drive1541 — CBM 1541 disk drive, software IEC state machine.
//
// Instead of emulating the 1541's internal 6502+VIA hardware, this class
// implements the CBM serial bus protocol directly in software.  It handles
// the standard KERNAL loading sequence (LOAD"name",8,1 / LOAD"*",8,1) and
// streams file bytes from a mounted .d64 image over the IEC bus.
//
// Fast loaders that bit-bang the IEC lines directly will not work; those
// require full VIA+ROM emulation (a future phase).
//
// IEC protocol summary (CBM serial, not IEEE-488):
//   ATN low  → host is sending a command byte
//   Byte transfer uses CLK/DATA handshake (CLK high = ready, DATA low = busy)
//   Commands: LISTEN (0x20+dev), TALK (0x40+dev), OPEN (0x60+ch),
//             DATA  (0x60+ch),  CLOSE(0xE0+ch), UNLISTEN(0x3F), UNTALK(0x5F)
// ---------------------------------------------------------------------------
class Drive1541 : public IIECDevice, public IPeripheral, public IHasPanel {
public:
    explicit Drive1541(int deviceNumber = 8);

    // -----------------------------------------------------------------------
    // IIECDevice
    // -----------------------------------------------------------------------
    void     setIECLines(IECLines host) override;
    IECLines getIECLines() const override { return driven_; }

    // -----------------------------------------------------------------------
    // IPeripheral
    // -----------------------------------------------------------------------
    const char*        peripheralName() const override;
    const std::string& mountedImage()   const override {
        return t64_.isLoaded() ? t64_.path() : image_.path();
    }
    bool               mount(const std::string& path) override;
    void               eject()          override;
    const std::string& mountError()     const override { return mountError_; }
    std::vector<std::string> mediaExtensions() const override { return { "d64", "t64" }; }
    const char*        mediaKind()      const override { return "Disk drive"; }
    bool               activity()       const override { return state_ != State::Idle; }

    // -----------------------------------------------------------------------
    // IHasPanel
    // -----------------------------------------------------------------------
    void drawPanelContent() override;

    // Returns file data as [lo(loadAddr), hi(loadAddr), data...] for warp load.
    // name is ASCII (already PETSCII-converted); "*" loads the first PRG.
    std::vector<uint8_t> loadFile(const std::string& name);

    // Serve the load the C64 KERNAL is about to do (name, secondary address and
    // target taken from its zero page) straight into RAM. False if there is
    // no such file. Used as Machine's warp-load handler.
    bool warpLoadInto(Memory& ram);

    // Warp load toggle — when true and an image is mounted, LOAD is intercepted
    // at the KERNAL level without using the IEC bus.  Toggling fires onWarpToggle.
    bool warpEnabled() const { return warpEnabled_; }
    void setWarpEnabled(bool enabled) {
        if (warpEnabled_ == enabled) return;
        warpEnabled_ = enabled;
        if (onWarpToggle) onWarpToggle(warpEnabled_);
    }
    std::function<void(bool)> onWarpToggle;

    // -----------------------------------------------------------------------
    // Reset IEC state machine without ejecting the disk image.
    // Call whenever the host machine resets (C64 F8 / cold boot).
    // -----------------------------------------------------------------------
    void reset();

    // -----------------------------------------------------------------------
    // Clock — call once per C64 clock cycle (≈ 1 MHz).
    // Drives the IEC bit-bang handshake timing.
    // -----------------------------------------------------------------------
    void clock();

    int deviceNumber() const { return deviceNumber_; }

private:
    std::vector<uint8_t> getDirectoryData();
    int      deviceNumber_;
    D64Image image_;
    T64Image t64_;
    std::string mountError_;
    std::string peripheralName_;  // cached "Drive 8 (1541)" string
    bool        warpEnabled_ = false;

    // -----------------------------------------------------------------------
    // IEC line state we are driving (all released / high by default)
    // -----------------------------------------------------------------------
    IECLines driven_  = { true, true, true };
    IECLines hostIn_  = { true, true, true };  // last state received from host

    // -----------------------------------------------------------------------
    // Protocol state machine
    // -----------------------------------------------------------------------
    enum class State {
        Idle,
        // ATN sequence
        AtnWaitClkLow,      // ATN just fell; hold DATA low, wait for CLK to be asserted
        AtnWaitClkHigh,     // CLK now low; wait for host to release CLK (ready-to-send)
        AtnReceiveBit,      // sampling DATA on CLK falling edge
        AtnBitSettle,       // wait one cycle after acknowledging byte
        // Listener (host → drive)
        ListenWaitClkHigh,  // wait for host to release CLK (ready-to-send)
        ListenBitSettle,    // wait one cycle after DATA driven
        ListenReceiveBit,   // sample DATA on CLK falling edge
        ListenEOI,          // EOI handshake
        // Talker (drive → host)
        TalkStart,          // wait for C64 to pull CLK low
        TalkWaitClkHigh,    // wait for C64 to release CLK
        TalkEOI,            // signal EOI (hold CLK low)
        TalkNormalReady,    // hold CLK low briefly
        TalkWaitHostDataHigh, // wait for C64 to release DATA
        TalkSendBit,        // pull CLK low, set DATA
        TalkHoldBit,        // release CLK (C64 samples)
        TalkBitSettle,      // hold DATA briefly after CLK rises
        TalkByteACK,        // CLK=0 DATA=1, wait for host DATA=0 frame ack
    };

    State   state_     = State::Idle;
    bool    listening_ = false;   // this device is the active LISTENER
    bool    talking_   = false;   // this device is the active TALKER
    int     channel_   = -1;

    // Byte being shifted in/out
    uint8_t shiftReg_  = 0;
    int     bitCount_  = 0;

    // Previous line values (edge detection)
    bool prevClk_  = true;
    bool prevAtn_  = true;

    bool clkRoseFlag_ = false;

    int  talkEoiCycles_ = 0;    // diagnostic counter for time spent in TalkEOI

    // Transmit queue filled by command processing
    std::vector<uint8_t> txBuf_;
    size_t               txPos_ = 0;
    bool                 txEOI_ = false;  // next byte is the last

    // Receive accumulator (command / OPEN channel data)
    std::vector<uint8_t> rxBuf_;

    // Open channels: channel 0-15 are secondary addresses (15 is the command channel
    // used for OPEN/LOAD and TALK/DATA transfers).
    struct Channel {
        bool               open  = false;
        std::vector<uint8_t> data;
        size_t             pos   = 0;
    };
    Channel channels_[16];

    // Timing counters (in clock cycles)
    int  waitCycles_ = 0;
    int  eoiTimer_   = 0;

    // Event log for debug panel
    struct LogEntry { std::string msg; };
    std::vector<LogEntry> log_;
    void logEvent(std::string msg) {
        log_.push_back({std::move(msg)});
        if (log_.size() > 512) log_.erase(log_.begin());
    }

    // -----------------------------------------------------------------------
    // Protocol helpers
    // -----------------------------------------------------------------------
    void handleAtnByte(uint8_t byte);
    void handleListenByte(uint8_t byte);
    void openChannel(int ch, const std::string& name);

    // Set all driven lines to released (high)
    void releaseAll() { driven_ = { true, true, true }; }
};
