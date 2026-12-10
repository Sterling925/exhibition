// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

/// @file test_reset_cause.cpp
/// @brief Tests for the reset cause.
/// @details
/// Two layers:
///   - ResetCause on its own: the bit layout, primary()'s priority order on the
///     flag combinations real chips produce, and name().
///   - GET_RESET_CAUSE end to end: a real BusController <-> RemoteTerminal pair
///     (paired FakeTransports) with the real SystemHandler, checking the value
///     recorded with set_reset_cause() reaches the BC little-endian.

#include "thirdparty/catch_amalgamated.hpp"

#include "../common/reset_cause.h"
#include "../communication/comms_watchdog.h"
#include "../communication/scheduler.h"
#include "../communication/message_header.h"
#include "../communication/offset_smoother.h"
#include "../communication/i_clock.h"
#include "../communication/i_frame_transport.h"
#include "../communication/fault_counter.h"
#include "../system/system_handler.h"
#include "../generated/command_ids.h"
#include "../common/helper_functions.h"

#include <cstring>
#include <deque>
#include <string>
#include <vector>


namespace {

/// @brief Fixed clock; the time-sync members are inert stubs so the
///        SystemHandler can be constructed.
class FakeClock : public IClock {
    public:
    uint32_t now_ms() const override { return 0u; }
    uint32_t now_bc_ms() const override { return 0u; }
    void set_bc_offset(const int32_t, const int32_t) override {}
    void set_bc_discipline(const uint32_t, const int32_t, const int32_t, const int32_t) override {}
    void get_bc_offset(int32_t& whole_ms, int32_t& fractional_ms) const override
    {
        whole_ms      = 0;
        fractional_ms = 0;
    }
    int32_t bc_skew_ppb() const override { return 0; }
    uint32_t tick_reload() const override { return 168000u; }
    uint32_t nominal_tick_reload() const override { return 168000u; }
    void set_tick_reload(uint32_t) override {}
    bool has_sync() const override { return false; }
    void set_has_sync(const bool) override {}
};


/// @brief Frame transport backed by std::deque; send() enqueues onto the
///        peer's rx so a BC and RT instance form a bidirectional bus.
class FakeTransport : public IFrameTransport {
    public:
    std::deque<std::vector<uint8_t>> rx_queue;
    FakeTransport* peer = nullptr;

    int32_t send(uint8_t const* bytes, uint32_t length) override
    {
        if (peer != nullptr) {
            peer->rx_queue.emplace_back(bytes, bytes + length);
        }
        return static_cast<int32_t>(length);
    }
    int32_t receive(uint8_t* out, uint32_t max_length) override
    {
        if (rx_queue.empty()) return 0;
        auto& front = rx_queue.front();
        uint32_t n = static_cast<uint32_t>(front.size());
        if (n > max_length) n = max_length;
        std::memcpy(out, front.data(), n);
        rx_queue.pop_front();
        return static_cast<int32_t>(n);
    }
    void reset_rx() override {}
};


struct Completion {
    bool                 fired  = false;
    Status               status = Status::Ok;
    std::vector<uint8_t> data;
};

void capture_completion(Status status, const MessageHeader&,
                        uint8_t const* data, uint32_t len, void* user)
{
    auto* c = static_cast<Completion*>(user);
    c->fired  = true;
    c->status = status;
    if (data != nullptr) {
        c->data.assign(data, data + len);
    }
}


/// @brief BC + RT wired back to back with the real SystemHandler on
///        sub-address 1.
struct ResetCauseRig {
    FakeTransport  tb, tr;
    FakeClock      bc_clock, rt_clock;
    BusController  bc;
    FaultCounter   rt_fc;
    RemoteTerminal rt;
    OffsetSmoother smoother;
    CommsWatchdog  wdog;
    SystemHandler  sys;

    ResetCauseRig()
        : bc(tb, bc_clock)
        , rt(tr, rt_clock, rt_fc)
        , sys(0, rt_clock, rt_fc, smoother, wdog)
    {
        tb.peer = &tr;
        tr.peer = &tb;
        rt.register_handler(1, &sys);
    }

    /// @brief Send GET_RESET_CAUSE as the generated client does and decode the
    ///        little-endian response into @p cause_out.
    Status get_reset_cause(uint32_t& cause_out)
    {
        Request r{};
        r.sub_address   = 1;
        r.priority      = MessagePriorities::Low;
        r.is_read       = true;
        r.cmd_inline[0] = static_cast<uint8_t>(SystemCmd::GetResetCause);
        r.cmd_size      = bytes_to_payload_size(1u);
        r.cmd_len       = payload_size_to_bytes(r.cmd_size);
        r.cmd_ext       = nullptr;
        r.resp_buf_max  = 16u;
        r.resp_ext      = nullptr;

        Completion comp;
        Status s = Status::Ok;
        if (!bc.submit(r, capture_completion, &comp, s)) {
            return s;
        }
        for (int i = 0; i < 100 && !comp.fired; ++i) {
            bc.tick();
            rt.tick();
        }
        if (!comp.fired) {
            return Status::Timeout;
        }
        if (comp.status == Status::Ok) {
            REQUIRE(comp.data.size() >= ResetCause::kRespBytes);
            cause_out = extract_u32_le(comp.data.data());
        }
        return comp.status;
    }
};

} // namespace


///////////////////////////////////////////////////////////////////////////////
// ResetCause on its own
///////////////////////////////////////////////////////////////////////////////

TEST_CASE("reset cause: bits are distinct and kAll covers exactly them", "[reset_cause]") {
    const uint32_t bits[] = {
        ResetCause::kPowerOn, ResetCause::kBrownOut, ResetCause::kPin,
        ResetCause::kSoftware, ResetCause::kIwdg, ResetCause::kWwdg,
        ResetCause::kLowPower, ResetCause::kOptionBytes, ResetCause::kFirewall,
    };
    uint32_t all = 0u;
    for (uint32_t b : bits) {
        REQUIRE((b & (b - 1u)) == 0u);   // one bit each
        REQUIRE((all & b) == 0u);        // no overlap
        all |= b;
    }
    REQUIRE(all == ResetCause::kAll);
    // The wire values are API: pin them.
    REQUIRE(ResetCause::kPowerOn == 0x001u);
    REQUIRE(ResetCause::kIwdg == 0x010u);
    REQUIRE(ResetCause::kFirewall == 0x100u);
    REQUIRE(ResetCause::kRespBytes == 4u);
}

TEST_CASE("reset cause: primary() picks the most specific flag", "[reset_cause]") {
    using RC = ResetCause;
    REQUIRE(RC::primary(0u) == 0u);
    // F4 power-on: POR, BOR and the pin flag together.
    REQUIRE(RC::primary(RC::kPowerOn | RC::kBrownOut | RC::kPin) == RC::kPowerOn);
    // L4-style power-on: only BOR (and pin).
    REQUIRE(RC::primary(RC::kBrownOut | RC::kPin) == RC::kBrownOut);
    // Internal resets also pulse NRST, so the pin flag rides along.
    REQUIRE(RC::primary(RC::kIwdg | RC::kPin) == RC::kIwdg);
    REQUIRE(RC::primary(RC::kWwdg | RC::kPin) == RC::kWwdg);
    REQUIRE(RC::primary(RC::kSoftware | RC::kPin) == RC::kSoftware);
    REQUIRE(RC::primary(RC::kLowPower | RC::kPin) == RC::kLowPower);
    REQUIRE(RC::primary(RC::kOptionBytes | RC::kPin) == RC::kOptionBytes);
    REQUIRE(RC::primary(RC::kFirewall | RC::kPin) == RC::kFirewall);
    // The pin flag alone: reset button / external NRST.
    REQUIRE(RC::primary(RC::kPin) == RC::kPin);
    // A watchdog beats a software reset if both are latched.
    REQUIRE(RC::primary(RC::kSoftware | RC::kIwdg) == RC::kIwdg);
    // Undefined bits are ignored.
    REQUIRE(RC::primary(0x8000u) == 0u);
    REQUIRE(RC::primary(0x8000u | RC::kSoftware) == RC::kSoftware);
    // Usable at compile time.
    static_assert(ResetCause::primary(ResetCause::kIwdg | ResetCause::kPin) == ResetCause::kIwdg,
                  "primary() is constexpr");
}

TEST_CASE("reset cause: name() of each bit, none, and unknown", "[reset_cause]") {
    using RC = ResetCause;
    REQUIRE(std::string(RC::name(0u)) == "none");
    REQUIRE(std::string(RC::name(RC::kPowerOn)) == "power-on");
    REQUIRE(std::string(RC::name(RC::kBrownOut)) == "brown-out");
    REQUIRE(std::string(RC::name(RC::kPin)) == "pin");
    REQUIRE(std::string(RC::name(RC::kSoftware)) == "software");
    REQUIRE(std::string(RC::name(RC::kIwdg)) == "IWDG");
    REQUIRE(std::string(RC::name(RC::kWwdg)) == "WWDG");
    REQUIRE(std::string(RC::name(RC::kLowPower)) == "low-power");
    REQUIRE(std::string(RC::name(RC::kOptionBytes)) == "option-bytes");
    REQUIRE(std::string(RC::name(RC::kFirewall)) == "firewall");
    REQUIRE(std::string(RC::name(RC::kIwdg | RC::kPin)) == "unknown");
    REQUIRE(std::string(RC::name(0x200u)) == "unknown");
}


///////////////////////////////////////////////////////////////////////////////
// GET_RESET_CAUSE over the wire
///////////////////////////////////////////////////////////////////////////////

TEST_CASE("reset cause: GET_RESET_CAUSE reports 0 until the RT records a cause", "[reset_cause]") {
    ResetCauseRig rig;
    REQUIRE(rig.sys.reset_cause() == 0u);
    uint32_t cause = 0xFFFFFFFFu;
    REQUIRE(rig.get_reset_cause(cause) == Status::Ok);
    REQUIRE(cause == 0u);
}

TEST_CASE("reset cause: GET_RESET_CAUSE returns the recorded bits little-endian", "[reset_cause]") {
    ResetCauseRig rig;
    rig.sys.set_reset_cause(ResetCause::kIwdg | ResetCause::kPin);
    REQUIRE(rig.sys.reset_cause() == (ResetCause::kIwdg | ResetCause::kPin));

    uint32_t cause = 0u;
    REQUIRE(rig.get_reset_cause(cause) == Status::Ok);
    REQUIRE(cause == (ResetCause::kIwdg | ResetCause::kPin));
    REQUIRE(ResetCause::primary(cause) == ResetCause::kIwdg);

    // All four bytes travel: a value with every byte non-zero round-trips.
    rig.sys.set_reset_cause(0x04030201u);
    REQUIRE(rig.get_reset_cause(cause) == Status::Ok);
    REQUIRE(cause == 0x04030201u);
}
