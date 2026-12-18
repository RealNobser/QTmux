#include "drivers/PcanDevice.hpp"
#include "drivers/PcanReadStatus.hpp"

// PEAK exposes an identical PCANBasic API across all three host platforms;
// only the header name and the addressable channel count differ.
// - macOS  : PCBUSB (mac-can.com), 8 USB channels
// - Windows: PCANBasic.dll, 16 USB channels
// - Linux  : libpcanbasic.so, 16 USB channels
#ifdef __APPLE__
#  include <PCBUSB.h>
#elif defined(_WIN32)
// PEAK's Windows PCANBasic.h is an ANSI-C header that relies on the Win32
// integer types (WORD/DWORD/BYTE/UINT64) and __cdecl but does not pull in
// <windows.h> itself — the includer must provide it first. WIN32_LEAN_AND_MEAN
// keeps the surface small; NOMINMAX prevents the min/max macros from clashing
// with std::min/std::max used elsewhere in this TU.
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <PCANBasic.h>
#else
#  include <PCANBasic.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <sstream>
#include <thread>

namespace mac_pcan::drivers {

namespace {

// PCBUSB on macOS defines PCAN_USBBUS1..8 only (USBBUS9..16 are gated by
// `#ifndef __APPLE__` in PCBUSB.h v0.13). Windows/Linux PCANBasic exposes
// the full 16-channel set.
#ifdef __APPLE__
constexpr std::array<std::uint16_t, 8> kUsbChannels{
    PCAN_USBBUS1, PCAN_USBBUS2, PCAN_USBBUS3, PCAN_USBBUS4,
    PCAN_USBBUS5, PCAN_USBBUS6, PCAN_USBBUS7, PCAN_USBBUS8,
};
#else
constexpr std::array<std::uint16_t, 16> kUsbChannels{
    PCAN_USBBUS1,  PCAN_USBBUS2,  PCAN_USBBUS3,  PCAN_USBBUS4,
    PCAN_USBBUS5,  PCAN_USBBUS6,  PCAN_USBBUS7,  PCAN_USBBUS8,
    PCAN_USBBUS9,  PCAN_USBBUS10, PCAN_USBBUS11, PCAN_USBBUS12,
    PCAN_USBBUS13, PCAN_USBBUS14, PCAN_USBBUS15, PCAN_USBBUS16,
};
#endif

constexpr std::uint16_t baudCodeFor(std::uint32_t bps) {
    switch (bps) {
        case 1'000'000: return PCAN_BAUD_1M;
        case 800'000:   return PCAN_BAUD_800K;
        case 500'000:   return PCAN_BAUD_500K;
        case 250'000:   return PCAN_BAUD_250K;
        case 125'000:   return PCAN_BAUD_125K;
        case 100'000:   return PCAN_BAUD_100K;
        case 50'000:    return PCAN_BAUD_50K;
        case 20'000:    return PCAN_BAUD_20K;
        case 10'000:    return PCAN_BAUD_10K;
        case 5'000:     return PCAN_BAUD_5K;
        default:        return 0;
    }
}

// CAN-FD bitrate strings for f_clock = 80 MHz (PCAN-USB-FD default).
// Format expected by CAN_InitializeFD; segment values follow Peak's
// reference matrix. Add more pairs as needed by the bus you're testing.
const char* fdBitrateStringFor(std::uint32_t nom, std::uint32_t data) {
    if (nom == 500'000 && data == 1'000'000)
        return "f_clock_mhz=80,nom_brp=10,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=8,data_tseg1=7,data_tseg2=2,data_sjw=2";
    if (nom == 500'000 && data == 2'000'000)
        return "f_clock_mhz=80,nom_brp=10,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=4,data_tseg1=7,data_tseg2=2,data_sjw=2";
    if (nom == 500'000 && data == 4'000'000)
        return "f_clock_mhz=80,nom_brp=10,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=2,data_tseg1=7,data_tseg2=2,data_sjw=2";
    if (nom == 500'000 && data == 5'000'000)
        return "f_clock_mhz=80,nom_brp=10,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=2,data_tseg1=5,data_tseg2=2,data_sjw=2";
    if (nom == 1'000'000 && data == 2'000'000)
        return "f_clock_mhz=80,nom_brp=5,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=4,data_tseg1=7,data_tseg2=2,data_sjw=2";
    if (nom == 1'000'000 && data == 4'000'000)
        return "f_clock_mhz=80,nom_brp=5,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=2,data_tseg1=7,data_tseg2=2,data_sjw=2";
    if (nom == 1'000'000 && data == 5'000'000)
        return "f_clock_mhz=80,nom_brp=5,nom_tseg1=12,nom_tseg2=3,nom_sjw=3,"
               "data_brp=2,data_tseg1=5,data_tseg2=2,data_sjw=2";
    return nullptr;
}

std::uint64_t timestampToMicroseconds(const TPCANTimestamp& ts) {
    const std::uint64_t millis =
        (static_cast<std::uint64_t>(ts.millis_overflow) << 32) | ts.millis;
    return millis * 1000ULL + ts.micros;
}

std::string errorText(unsigned long status) {
    char buf[256] = {};
    if (CAN_GetErrorText(static_cast<TPCANStatus>(status), 0,
                         reinterpret_cast<LPSTR>(buf)) == PCAN_ERROR_OK) {
        return std::string(buf);
    }
    return "PCBUSB error";
}

// The read rule in PcanReadStatus.hpp is written without PEAK headers; pin its
// values to the header this TU is compiled with (real SDK or pcan-stub).
static_assert(pcanstatus::kOk         == PCAN_ERROR_OK);
static_assert(pcanstatus::kBusLight   == PCAN_ERROR_BUSLIGHT);
static_assert(pcanstatus::kBusHeavy   == PCAN_ERROR_BUSHEAVY);
static_assert(pcanstatus::kBusOff     == PCAN_ERROR_BUSOFF);
static_assert(pcanstatus::kQRcvEmpty  == PCAN_ERROR_QRCVEMPTY);
static_assert(pcanstatus::kQOverrun   == PCAN_ERROR_QOVERRUN);
static_assert(pcanstatus::kBusPassive == PCAN_ERROR_BUSPASSIVE);
static_assert(pcanstatus::kAnyBusErr  == PCAN_ERROR_ANYBUSERR);

}  // namespace

PcanDevice::~PcanDevice() {
    close();
}

std::uint16_t PcanDevice::handleFromString(const std::string& s) {
    for (auto h : kUsbChannels) {
        if (s == stringFromHandle(h)) {
            return h;
        }
    }
    return 0;
}

std::string PcanDevice::stringFromHandle(std::uint16_t handle) {
    for (std::size_t i = 0; i < kUsbChannels.size(); ++i) {
        if (kUsbChannels[i] == handle) {
            std::ostringstream os;
            os << "PCAN_USBBUS" << (i + 1);
            return os.str();
        }
    }
    return "PCAN_NONEBUS";
}

std::vector<core::DeviceInfo> PcanDevice::enumerate() {
    std::vector<core::DeviceInfo> result;
    for (std::uint16_t channel : kUsbChannels) {
        DWORD condition = 0;
        if (CAN_GetValue(channel, PCAN_CHANNEL_CONDITION,
                         &condition, sizeof(condition)) != PCAN_ERROR_OK) {
            continue;
        }
        const bool available = (condition & PCAN_CHANNEL_AVAILABLE) != 0;
        if (!available) {
            continue;
        }

        core::DeviceInfo info;
        info.handle = stringFromHandle(channel);

        char name[256] = {};
        if (CAN_GetValue(channel, PCAN_HARDWARE_NAME, name, sizeof(name)) == PCAN_ERROR_OK
            && name[0] != '\0') {
            info.name = std::string(name);
        } else {
            info.name = info.handle;
        }

        DWORD features = 0;
        if (CAN_GetValue(channel, PCAN_CHANNEL_FEATURES,
                         &features, sizeof(features)) == PCAN_ERROR_OK) {
            info.supportsFd = (features & FEATURE_FD_CAPABLE) != 0;
        }

        // Readable without opening the channel (verified on hardware). Left
        // unset rather than defaulted when the driver declines — 0 is a real
        // value an unconfigured FD adapter reports.
        DWORD deviceId = 0;
        if (CAN_GetValue(channel, PCAN_DEVICE_ID,
                         &deviceId, sizeof(deviceId)) == PCAN_ERROR_OK) {
            info.deviceId = static_cast<std::uint32_t>(deviceId);
        }

        result.push_back(std::move(info));
    }
    return result;
}

bool PcanDevice::open(const core::DeviceInfo& device, const core::BitrateConfig& config) {
    if (open_) {
        close();
    }

    const std::uint16_t handle = handleFromString(device.handle);
    if (handle == 0) {
        setError("unknown channel handle: " + device.handle);
        return false;
    }

    const bool wantFd = config.dataBps.has_value();
    TPCANStatus init = PCAN_ERROR_OK;

    if (wantFd) {
        const char* bitrateStr = fdBitrateStringFor(config.nominalBps, *config.dataBps);
        if (!bitrateStr) {
            setError("unsupported CAN-FD bitrate pair: " +
                     std::to_string(config.nominalBps) + "/" +
                     std::to_string(*config.dataBps));
            return false;
        }
        // PCBUSB takes a non-const LPSTR; the string is read-only by the
        // library but the signature requires the cast.
        init = CAN_InitializeFD(handle, const_cast<char*>(bitrateStr));
    } else {
        const std::uint16_t baud = baudCodeFor(config.nominalBps);
        if (baud == 0) {
            setError("unsupported nominal bitrate: " + std::to_string(config.nominalBps));
            return false;
        }
        init = CAN_Initialize(handle, baud, 0, 0, 0);
    }

    if (init != PCAN_ERROR_OK) {
        recordError(init, wantFd ? "CAN_InitializeFD" : "CAN_Initialize");
        return false;
    }

    if (config.listenOnly) {
        DWORD value = PCAN_PARAMETER_ON;
        const TPCANStatus s = CAN_SetValue(handle, PCAN_LISTEN_ONLY, &value, sizeof(value));
        if (s != PCAN_ERROR_OK) {
            recordError(s, "CAN_SetValue(LISTEN_ONLY)");
            CAN_Uninitialize(handle);
            return false;
        }
    }

#ifdef PCAN_ALLOW_ERROR_FRAMES
    {
        // Ask the driver to deliver bus error frames as PCAN_MESSAGE_ERRFRAME
        // messages — read() maps them to CanFrame::ErrorFrame so the trace can
        // show them. Best effort ON PURPOSE, and no recordError(): a library
        // that rejects the parameter is stating a capability, not failing —
        // the session is fully usable without error-frame delivery, and a
        // recorded "failure" here would read as a receive-path fault in
        // /api/v1/status (device_errors) on every open.
        DWORD value = PCAN_PARAMETER_ON;
        (void)CAN_SetValue(handle, PCAN_ALLOW_ERROR_FRAMES, &value, sizeof(value));
    }
#endif

    channel_ = handle;
    open_ = true;
    isFd_ = wantFd;
    setError({});
    return true;
}

void PcanDevice::close() {
    if (!open_) {
        return;
    }
    CAN_Uninitialize(channel_);
    open_ = false;
    isFd_ = false;
    channel_ = 0;
}

bool PcanDevice::isOpen() const {
    return open_;
}

bool PcanDevice::read(core::CanFrame& out, std::chrono::milliseconds timeout) {
    if (!open_) {
        setError("device not open");
        return false;
    }

    // Polled read with sub-millisecond sleeps until timeout. Selects the
    // classic or FD path depending on how the channel was initialized; read
    // once, so one call never mixes the two buffers.
    const bool fd = isFd_.load();
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    TPCANMsg msg{};
    TPCANTimestamp ts{};
    TPCANMsgFD msgFd{};
    TPCANTimestampFD tsFd{};

    for (;;) {
        // An id no CAN frame can carry: if it is still there after the call,
        // the driver handed out no message, whatever it returned.
        msg.ID = pcanstatus::kUnwrittenId;
        msg.MSGTYPE = 0;
        msgFd.ID = pcanstatus::kUnwrittenId;
        msgFd.MSGTYPE = 0;
        TPCANStatus status;
        if (fd) {
            status = CAN_ReadFD(channel_, &msgFd, &tsFd);
        } else {
            status = CAN_Read(channel_, &msg, &ts);
        }
        // Bus-state bits on the return value are not a read failure: the
        // buffers hold a valid message and the state stays visible through
        // busStatus(). See PcanReadStatus.hpp for what is measured and what
        // is only read.
        const auto outcome = pcanstatus::classifyRead(status);
        const bool written = (fd ? msgFd.ID : msg.ID) != pcanstatus::kUnwrittenId;
        if (pcanstatus::reportsQueueOverrun(status)) {
            // Frames were lost before this read. Reported whatever follows:
            // a kept message, a dropped status message or no message at all.
            recordError(status, fd ? "CAN_ReadFD (receive queue overrun, frames lost)"
                                   : "CAN_Read (receive queue overrun, frames lost)");
        }
        if (outcome == pcanstatus::ReadOutcome::Message && written) {
            const std::uint32_t mtype = fd ? msgFd.MSGTYPE : msg.MSGTYPE;
            if (mtype & PCAN_MESSAGE_STATUS) {
                // A PCAN status message is the DRIVER talking, not bus
                // traffic — mapped as a data frame it would invent a frame
                // with a garbage id in the trace. Bus state is polled via
                // CAN_GetStatus in busStatus(); drop the message here,
                // silently, whatever state bits came with it (measured: 0x8,
                // 0x4 and 0x0; the PCAN-USB sent one every second while in
                // warning, the PCAN-USB FD one per state change). The
                // next round starts from kUnwrittenId again, so only a status
                // message the driver really dequeued can bring us back here.
                continue;
            }
            out = core::CanFrame{};
            if (fd) {
                out.id  = msgFd.ID;
                out.dlc = msgFd.DLC;
                if (mtype & PCAN_MESSAGE_EXTENDED) out.flags |= core::CanFrame::Extended;
                if (mtype & PCAN_MESSAGE_RTR)      out.flags |= core::CanFrame::Rtr;
                if (mtype & PCAN_MESSAGE_FD)       out.flags |= core::CanFrame::Fd;
                if (mtype & PCAN_MESSAGE_BRS)      out.flags |= core::CanFrame::Brs;
                if (mtype & PCAN_MESSAGE_ESI)      out.flags |= core::CanFrame::Esi;
                const std::size_t n = std::min<std::size_t>(out.payloadBytes(), out.data.size());
                std::memcpy(out.data.data(), msgFd.DATA, n);
                out.timestamp_us = tsFd;  // already µs
            } else {
                out.id  = msg.ID;
                out.dlc = msg.LEN;
                if (mtype & PCAN_MESSAGE_EXTENDED) out.flags |= core::CanFrame::Extended;
                if (mtype & PCAN_MESSAGE_RTR)      out.flags |= core::CanFrame::Rtr;
                const std::size_t n = std::min<std::size_t>(msg.LEN, 8);
                std::memcpy(out.data.data(), msg.DATA, n);
                out.timestamp_us = timestampToMicroseconds(ts);
            }
            if (mtype & PCAN_MESSAGE_ERRFRAME) {
                // Delivered only when open() could enable
                // PCAN_ALLOW_ERROR_FRAMES; id/dlc/data stay exactly as the
                // driver reported them.
                out.flags |= core::CanFrame::ErrorFrame;
            }
            return true;
        }
        if (outcome == pcanstatus::ReadOutcome::Failure) {
            // A real failure (no bus-state code, not exactly empty). Surface
            // but don't tear the channel down — the worker decides.
            recordError(status, fd ? "CAN_ReadFD" : "CAN_Read");
            return false;
        }
        // Empty, or a state code that came without a message: nothing to
        // hand out; the state stays visible through busStatus().
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
}

bool PcanDevice::write(const core::CanFrame& frame) {
    if (!open_) {
        setError("device not open");
        return false;
    }

    if (isFd_) {
        TPCANMsgFD msg{};
        msg.ID = frame.id;
        msg.DLC = frame.dlc;
        std::uint32_t mtype = PCAN_MESSAGE_STANDARD;
        if (frame.isExtended())                 mtype |= PCAN_MESSAGE_EXTENDED;
        if (frame.isFd())                       mtype |= PCAN_MESSAGE_FD;
        if (frame.flags & core::CanFrame::Brs)  mtype |= PCAN_MESSAGE_BRS;
        if (frame.flags & core::CanFrame::Esi)  mtype |= PCAN_MESSAGE_ESI;
        if (frame.isRtr())                      mtype |= PCAN_MESSAGE_RTR;
        msg.MSGTYPE = static_cast<TPCANMessageType>(mtype);
        const std::size_t n = std::min<std::size_t>(frame.payloadBytes(), sizeof(msg.DATA));
        std::memcpy(msg.DATA, frame.data.data(), n);

        const TPCANStatus status = CAN_WriteFD(channel_, &msg);
        if (status != PCAN_ERROR_OK) {
            recordError(status, "CAN_WriteFD");
            return false;
        }
    } else {
        TPCANMsg msg{};
        msg.ID = frame.id;
        msg.LEN = std::min<std::uint8_t>(frame.dlc, 8);
        std::uint32_t mtype = PCAN_MESSAGE_STANDARD;
        if (frame.isExtended()) mtype |= PCAN_MESSAGE_EXTENDED;
        if (frame.isRtr())      mtype |= PCAN_MESSAGE_RTR;
        msg.MSGTYPE = static_cast<TPCANMessageType>(mtype);
        std::memcpy(msg.DATA, frame.data.data(), msg.LEN);

        const TPCANStatus status = CAN_Write(channel_, &msg);
        if (status != PCAN_ERROR_OK) {
            recordError(status, "CAN_Write");
            return false;
        }
    }
    return true;
}

std::string PcanDevice::lastError() const {
    // Read under the same lock setError() writes under. Without it, polling
    // this from the GUI while the RX worker or the replay driver assigns is
    // a data race on a std::string — the same class of bug that aborted
    // playback in bdc7daa, just from the reading side.
    std::lock_guard<std::mutex> lk(errorMtx_);
    return lastError_;
}

core::ICanDevice::BusStatus PcanDevice::busStatus() const noexcept {
    if (!open_) return core::ICanDevice::BusStatus::Unknown;
    const TPCANStatus s = CAN_GetStatus(channel_);
    // Priority: BUSOFF > PASSIVE > HEAVY (warning) > LIGHT > OK.
    // PCBUSB bit-packs multiple error flags; check the worst first.
    if (s & PCAN_ERROR_BUSOFF)     return core::ICanDevice::BusStatus::BusOff;
    if (s & PCAN_ERROR_BUSPASSIVE) return core::ICanDevice::BusStatus::Passive;
    if (s & (PCAN_ERROR_BUSHEAVY | PCAN_ERROR_BUSLIGHT))
                                   return core::ICanDevice::BusStatus::Warning;
    return core::ICanDevice::BusStatus::Ok;
}

void PcanDevice::setError(std::string text) {
    std::lock_guard<std::mutex> lk(errorMtx_);
    lastError_ = std::move(text);
}

void PcanDevice::recordError(unsigned long status, const char* op) {
    // Count BEFORE formatting: the string is overwritten by the next
    // failure, so without this the second and every further error left no
    // trace at all. This is the only place the driver admits to a fault.
    errorCount_.fetch_add(1, std::memory_order_relaxed);
    // Format OUTSIDE the lock — errorText() calls into PCBUSB and we hold
    // this mutex on the TX hot path.
    std::ostringstream os;
    os << op << " failed: 0x" << std::hex << status << " (" << errorText(status) << ")";
    setError(os.str());
}

std::uint64_t PcanDevice::errorCount() const noexcept {
    return errorCount_.load(std::memory_order_relaxed);
}

core::ICanDevice::BusErrorCounters PcanDevice::busErrorCounters() const noexcept {
    core::ICanDevice::BusErrorCounters c;
    // tec/rec stay nullopt on EVERY platform: no PEAK API reports the
    // controller's fault-confinement counters — the portable health signal
    // is busStatus() (PCAN_ERROR_BUSLIGHT/HEAVY/PASSIVE/BUSOFF).
#if defined(__APPLE__) && defined(PCAN_EXT_ERR_COUNTER)
    // PCBUSB-only UVS extension: how many error frames the driver has seen
    // since the channel was initialised. The header documents no width for
    // the parameter, so probe the DWORD first (the PCANBasic convention for
    // counters) and fall back to 64-bit; a library that rejects both simply
    // reports nothing — never a made-up zero.
    if (!open_) return c;
    DWORD v32 = 0;
    if (CAN_GetValue(channel_, PCAN_EXT_ERR_COUNTER, &v32, sizeof(v32)) ==
        PCAN_ERROR_OK) {
        c.errorFrames = v32;
        return c;
    }
    std::uint64_t v64 = 0;
    if (CAN_GetValue(channel_, PCAN_EXT_ERR_COUNTER, &v64, sizeof(v64)) ==
        PCAN_ERROR_OK) {
        c.errorFrames = v64;
    }
#endif
    return c;
}

}  // namespace mac_pcan::drivers
