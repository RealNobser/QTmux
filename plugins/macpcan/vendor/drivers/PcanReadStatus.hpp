#pragma once

// How to read the TPCANStatus that CAN_Read / CAN_ReadFD return.
//
// Contract: bus-state bits on the return value are NOT a read failure.
//
// - Measured 2026-12-17 (PCBUSB 0.13, api 4.9.0.1, PCAN-USB and PCAN-USB FD,
//   125 kbit/s, Enzo test bench): while the controller stood in "warning",
//   PCBUSB returned every received data frame with 0x8 (BUSHEAVY), once with
//   0x4 (BUSLIGHT) on the way back to OK, always with a fully written
//   message and timestamp buffer. An empty queue came back as exactly 0x20,
//   never combined with a bus bit, and never with a written buffer. Status
//   messages (MSGTYPE 0x80) came back with 0x8, 0x4 or 0x0.
// - Read (PEAK PCAN-Basic documentation, CAN_Read / CAN_ReadFD "Returns",
//   Windows V5.1.0.1194): for BUSLIGHT, BUSHEAVY (= BUSWARNING), BUSPASSIVE
//   and BUSOFF "MessageBuffer and TimestampBuffer are valid in this case".
//   Linux libpcanbasic 4.10.0.4 and Windows are read, not measured.
// - Read (PCBUSB 0.13 disassembly): an empty queue returns 0x20 directly;
//   after dequeuing a frame CAN_Read/CAN_ReadFD return the channel's status
//   word masked with 0x4003C. That mask includes 0x20, so a dequeued frame
//   with 0x20 set cannot be ruled out from the code (never measured).
//   QOVERRUN (0x40) is returned WITH the dequeued message copied out.
//
// Treating any non-zero value as a failure therefore dropped every frame
// received while the adapter was in warning: it went deaf until its own
// successful transmissions brought it back (measured: about 30 own frames;
// CAN_Reset does not end the state, receiving alone does not either).
//
// Because not every combination is documented, the caller does not trust the
// code alone: it fills the message id with kUnwrittenId before each call and
// hands a message out only if the driver overwrote it.
//
// Deliberately free of PEAK headers so the rule can be tested on every CI
// platform. PcanDevice.cpp static_asserts these values against the header it
// is compiled with (pcan-stub in the test program and in the stub builds; the
// real PCBUSB.h in every macOS build; the real Windows / Linux header only in
// a build against the vendor SDK, i.e. the release builds).

#include <cstdint>

namespace mac_pcan::drivers::pcanstatus {

inline constexpr std::uint32_t kOk         = 0x00000U;
inline constexpr std::uint32_t kBusLight   = 0x00004U;
inline constexpr std::uint32_t kBusHeavy   = 0x00008U;  // = BUSWARNING
inline constexpr std::uint32_t kBusOff     = 0x00010U;
inline constexpr std::uint32_t kQRcvEmpty  = 0x00020U;
inline constexpr std::uint32_t kQOverrun   = 0x00040U;
inline constexpr std::uint32_t kBusPassive = 0x40000U;
inline constexpr std::uint32_t kAnyBusErr =
    kBusLight | kBusHeavy | kBusOff | kBusPassive;  // = PCAN_ERROR_ANYBUSERR

// Written into the message id before each read. No CAN frame carries it
// (29-bit ids end at 0x1FFFFFFF), so it still being there means "no message".
inline constexpr std::uint32_t kUnwrittenId = 0xFFFFFFFFU;

enum class ReadOutcome {
    // The buffers may hold a message: a data frame, an error frame or a
    // status message. The caller hands it out only if the buffer was written
    // (kUnwrittenId gone) and still checks MSGTYPE. Bus-state bits only
    // describe the channel; busStatus() reports them.
    Message,
    // Nothing to read: exactly PCAN_ERROR_QRCVEMPTY.
    Empty,
    // A real read failure: record it, the buffers are not to be trusted.
    Failure,
};

// Decisions for codes nobody measured: 0x20 together with a bus bit or with
// QOVERRUN is a Message, so the buffer decides (written: a frame, not
// written: empty) instead of losing a frame or inventing one. Everything
// else that is not a bus bit, QOVERRUN or QRCVEMPTY stays a Failure,
// including PCAN_ERROR_OVERRUN (0x2) and PCAN_ERROR_CAUTION (0x2000000).
constexpr ReadOutcome classifyRead(std::uint32_t status) noexcept {
    if (status == kQRcvEmpty) return ReadOutcome::Empty;
    if ((status & ~(kAnyBusErr | kQOverrun | kQRcvEmpty)) == 0U) return ReadOutcome::Message;
    return ReadOutcome::Failure;
}

// QOVERRUN together with a message: the message is valid (PCBUSB copies it
// out, read in the disassembly, not measured), but frames were lost BEFORE it
// because the receive queue was read too late. PcanDevice keeps the message
// and records the loss as an error, so it shows in errorCount() and
// lastError(). Windows and Linux do not document QOVERRUN for CAN_Read (read).
constexpr bool reportsQueueOverrun(std::uint32_t status) noexcept {
    return (status & kQOverrun) != 0U && classifyRead(status) == ReadOutcome::Message;
}

}  // namespace mac_pcan::drivers::pcanstatus
