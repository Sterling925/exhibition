// SPDX-License-Identifier: MIT OR Apache-2.0
// SPDX-FileCopyrightText: 2026 https://github.com/Sterling925

/// @file test_comms_watchdog.cpp
/// @brief Tests for the communication watchdog.
/// @details
/// Two layers:
///   - CommsWatchdog on its own: limit range, expiry boundary, counter wrap.
///   - The RT side end to end: a real BusController <-> RemoteTerminal pair
///     (paired FakeTransports) with the real SystemHandler, checking that
///     COMMS_WATCHDOG_ENABLE / _DISABLE arm and disarm it over the wire, and
///     that RemoteTerminal::last_activity_ms() -- what the generated tick_rt()
///     measures silence from -- restarts on any valid command and when a slow
///     handler finishes, but not on a frame with a bad header CRC.

#include "thirdparty/catch_amalgamated.hpp"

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
#include <vector>


namespace {

/// @brief Settable millisecond clock. Only now_ms() matters here; the time-sync
///        members are inert stubs so the SystemHandler can be constructed.
class FakeClock : public IClock {
    public:
    uint32_t m_now_ms = 0;

    uint32_t now_ms() const override { return m_now_ms; }
    uint32_t now_bc_ms() const override { return m_now_ms; }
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


/// @brief Frame transport backed by std::deque; send() also enqueues onto the
///        peer's rx so a BC and RT instance can be wired as a bidirectional bus.
class FakeTransport : public IFrameTransport {
    public:
    std::deque<std::vector<uint8_t>> rx_queue;
    FakeTransport* peer = nullptr;

    int32_t send(uint8_t const* bytes, uint32_t length) override
    {
        std::vector<uint8_t> v(bytes, bytes + length);
        if (peer != nullptr) {
            peer->rx_queue.push_back(v);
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


/// @brief Handler that takes @p cost_ms of RT clock time to run, standing in
///        for a slow device operation (e.g. a QSPI erase).
class SlowHandler : public ISubAddressHandler {
    public:
    SlowHandler(FakeClock& clock, uint32_t cost_ms) : m_clock(clock), m_cost_ms(cost_ms) {}

    Status handle(const MessageHeader&, uint8_t const*, uint8_t*, uint32_t,
                  uint32_t& resp_len_out) override
    {
        m_clock.m_now_ms += m_cost_ms;
        resp_len_out = 0;
        return Status::Ok;
    }

    private:
    FakeClock& m_clock;
    uint32_t   m_cost_ms;
};


struct Completion {
    bool   fired  = false;
    Status status = Status::Ok;
};

void capture_completion(Status status, const MessageHeader&,
                        uint8_t const*, uint32_t, void* user)
{
    auto* c = static_cast<Completion*>(user);
    c->fired  = true;
    c->status = status;
}


/// @brief BC + RT wired back to back, with the real SystemHandler on
///        sub-address 1 and a SlowHandler on sub-address 2.
struct WatchdogRig {
    static constexpr uint32_t kSlowCostMs = 500u;

    FakeTransport  tb, tr;
    FakeClock      bc_clock, rt_clock;
    BusController  bc;
    FaultCounter   rt_fc;
    RemoteTerminal rt;
    OffsetSmoother smoother;
    CommsWatchdog  wdog;
    SystemHandler  sys;
    SlowHandler    slow;

    WatchdogRig()
        : bc(tb, bc_clock)
        , rt(tr, rt_clock, rt_fc)
        , sys(0, rt_clock, rt_fc, smoother, wdog)
        , slow(rt_clock, kSlowCostMs)
    {
        tb.peer = &tr;
        tr.peer = &tb;
        rt.register_handler(1, &sys);
        rt.register_handler(2, &slow);
    }

    /// @brief Submit @p req and tick both ends until it completes. The clocks
    ///        are not advanced, so every frame lands at the current RT time.
    Status run(const Request& req)
    {
        Completion comp;
        Status s = Status::Ok;
        if (!bc.submit(req, capture_completion, &comp, s)) {
            return s;
        }
        for (int i = 0; i < 100 && !comp.fired; ++i) {
            bc.tick();
            rt.tick();
        }
        return comp.fired ? comp.status : Status::Timeout;
    }

    /// @brief Build a command, padded to its wire slot exactly as the generated
    ///        client's stage_inline_cmd() does.
    static Request make(uint8_t sub_address, bool is_read,
                        uint8_t const* cmd, uint32_t cmd_len)
    {
        Request r{};
        r.sub_address = sub_address;
        r.priority    = MessagePriorities::Medium;
        r.is_read     = is_read;
        std::memcpy(r.cmd_inline, cmd, cmd_len);
        r.cmd_size     = bytes_to_payload_size(cmd_len);
        r.cmd_len      = payload_size_to_bytes(r.cmd_size);
        r.cmd_ext      = nullptr;
        r.resp_buf_max = is_read ? 16u : 0u;
        r.resp_ext     = nullptr;
        return r;
    }

    Status enable(uint32_t limit_ms)
    {
        uint8_t cmd[CommsWatchdog::kEnableCmdBytes] = {
            static_cast<uint8_t>(SystemCmd::CommsWatchdogEnable)};
        emplace_u32_le(cmd + 1, limit_ms);
        return run(make(1, false, cmd, sizeof(cmd)));
    }

    Status disable()
    {
        const uint8_t cmd[1] = {static_cast<uint8_t>(SystemCmd::CommsWatchdogDisable)};
        return run(make(1, false, cmd, sizeof(cmd)));
    }

    Status get_sys_tick()
    {
        const uint8_t cmd[1] = {static_cast<uint8_t>(SystemCmd::GetSysTick)};
        return run(make(1, true, cmd, sizeof(cmd)));
    }

    Status slow_command()
    {
        const uint8_t cmd[1] = {0x01};
        return run(make(2, false, cmd, sizeof(cmd)));
    }

    /// @brief What the generated tick_rt() checks after every rt.tick().
    bool expired() const
    {
        return wdog.expired(rt_clock.now_ms(), rt.last_activity_ms());
    }
};

} // namespace


///////////////////////////////////////////////////////////////////////////////
// CommsWatchdog on its own
///////////////////////////////////////////////////////////////////////////////

TEST_CASE("comms watchdog: disabled by default and never expires", "[comms_watchdog]") {
    CommsWatchdog w;
    REQUIRE_FALSE(w.enabled());
    REQUIRE(w.limit_ms() == 0u);
    REQUIRE_FALSE(w.expired(0xFFFFFFFFu, 0u));
}

TEST_CASE("comms watchdog: only limits in 100..0x7FFFFFFF ms are accepted", "[comms_watchdog]") {
    REQUIRE_FALSE(CommsWatchdog::limit_valid(0u));
    REQUIRE_FALSE(CommsWatchdog::limit_valid(99u));
    REQUIRE(CommsWatchdog::limit_valid(100u));
    REQUIRE(CommsWatchdog::limit_valid(0x7FFFFFFFu));
    REQUIRE_FALSE(CommsWatchdog::limit_valid(0x80000000u));
    REQUIRE_FALSE(CommsWatchdog::limit_valid(0xFFFFFFFFu));

    CommsWatchdog w;
    REQUIRE_FALSE(w.enable(99u));
    REQUIRE_FALSE(w.enabled());

    // A rejected re-arm leaves the armed limit in place.
    REQUIRE(w.enable(200u));
    REQUIRE_FALSE(w.enable(50u));
    REQUIRE(w.limit_ms() == 200u);
}

TEST_CASE("comms watchdog: expires only once MORE than the limit has passed", "[comms_watchdog]") {
    CommsWatchdog w;
    REQUIRE(w.enable(200u));
    REQUIRE_FALSE(w.expired(1000u, 1000u));
    REQUIRE_FALSE(w.expired(1200u, 1000u));   // exactly the limit: still in time
    REQUIRE(w.expired(1201u, 1000u));
}

TEST_CASE("comms watchdog: elapsed time is correct across the counter wrap", "[comms_watchdog]") {
    // Last activity 0x100 ms before the wrap, now 0x10 ms after it: 272 ms.
    const uint32_t last = 0xFFFFFF00u;
    const uint32_t now  = 0x00000010u;
    CommsWatchdog w;
    REQUIRE(w.enable(300u));
    REQUIRE_FALSE(w.expired(now, last));
    REQUIRE(w.enable(200u));
    REQUIRE(w.expired(now, last));
}

TEST_CASE("comms watchdog: disable stops expiry and re-enable takes the new limit", "[comms_watchdog]") {
    CommsWatchdog w;
    REQUIRE(w.enable(200u));
    REQUIRE(w.expired(1300u, 1000u));
    w.disable();
    REQUIRE_FALSE(w.enabled());
    REQUIRE_FALSE(w.expired(1300u, 1000u));
    w.disable();   // idempotent
    REQUIRE_FALSE(w.enabled());
    REQUIRE(w.enable(400u));
    REQUIRE(w.limit_ms() == 400u);
    REQUIRE_FALSE(w.expired(1300u, 1000u));
}


///////////////////////////////////////////////////////////////////////////////
// RT end to end
///////////////////////////////////////////////////////////////////////////////

TEST_CASE("comms watchdog e2e: ENABLE arms and DISABLE disarms over the wire", "[comms_watchdog][e2e]") {
    WatchdogRig rig;
    REQUIRE(rig.enable(250u) == Status::Ok);
    REQUIRE(rig.wdog.enabled());
    REQUIRE(rig.wdog.limit_ms() == 250u);

    REQUIRE(rig.disable() == Status::Ok);
    REQUIRE_FALSE(rig.wdog.enabled());
    REQUIRE(rig.disable() == Status::Ok);   // already disabled: still Ok
}

TEST_CASE("comms watchdog e2e: an out-of-range limit is refused and changes nothing", "[comms_watchdog][e2e]") {
    WatchdogRig rig;
    REQUIRE(rig.enable(500u) == Status::Ok);
    REQUIRE(rig.enable(50u) == Status::RemoteFault);
    REQUIRE(rig.enable(0x80000000u) == Status::RemoteFault);
    REQUIRE(rig.wdog.limit_ms() == 500u);
}

TEST_CASE("comms watchdog e2e: any valid command restarts the window", "[comms_watchdog][e2e]") {
    WatchdogRig rig;
    rig.rt_clock.m_now_ms = 1000u;
    REQUIRE(rig.enable(200u) == Status::Ok);
    REQUIRE(rig.rt.last_activity_ms() == 1000u);

    rig.rt_clock.m_now_ms = 1150u;
    REQUIRE_FALSE(rig.expired());
    REQUIRE(rig.get_sys_tick() == Status::Ok);   // not a watchdog command
    REQUIRE(rig.rt.last_activity_ms() == 1150u);

    rig.rt_clock.m_now_ms = 1300u;   // 300 ms after ENABLE, 150 ms after the kick
    REQUIRE_FALSE(rig.expired());
    rig.rt_clock.m_now_ms = 1351u;   // 201 ms of silence
    REQUIRE(rig.expired());
}

TEST_CASE("comms watchdog e2e: a frame with a bad header CRC is not activity", "[comms_watchdog][e2e]") {
    WatchdogRig rig;
    rig.rt_clock.m_now_ms = 1000u;
    REQUIRE(rig.enable(200u) == Status::Ok);

    MessageHeader hdr;
    hdr.set_priority(MessagePriorities::Medium);
    hdr.set_command_flag(true);
    hdr.set_size(PayloadSizes::size_2);
    hdr.set_fault_flag(false);
    hdr.set_sub_address(1);
    hdr.set_payload_crc(0);
    hdr.update_header_crc();
    std::vector<uint8_t> bytes(6, 0);
    REQUIRE(hdr.serialize(bytes.data(), 6));
    bytes[5] ^= 0xFFu;   // corrupt the header CRC

    rig.rt_clock.m_now_ms = 1100u;
    const uint32_t faults_before = rig.rt_fc.value();
    rig.tr.rx_queue.push_back(bytes);
    rig.rt.tick();
    REQUIRE(rig.rt_fc.value() == faults_before + 1u);
    REQUIRE(rig.rt.last_activity_ms() == 1000u);

    rig.rt_clock.m_now_ms = 1201u;
    REQUIRE(rig.expired());
}

TEST_CASE("comms watchdog e2e: a handler slower than the limit does not trip it", "[comms_watchdog][e2e]") {
    WatchdogRig rig;
    rig.rt_clock.m_now_ms = 1000u;
    REQUIRE(rig.enable(200u) == Status::Ok);

    // The header arrives at 1000; the handler runs until 1500. The BC was
    // waiting for the reply, not silent, so the window restarts at 1500.
    REQUIRE(rig.slow_command() == Status::Ok);
    REQUIRE(rig.rt_clock.now_ms() == 1000u + WatchdogRig::kSlowCostMs);
    REQUIRE(rig.rt.last_activity_ms() == 1500u);
    REQUIRE_FALSE(rig.expired());

    rig.rt_clock.m_now_ms = 1701u;
    REQUIRE(rig.expired());
}
