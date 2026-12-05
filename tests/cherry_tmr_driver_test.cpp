// Exercise the production CHERRY TMR driver against recorded/simulated feature
// reports. No hardware access; every outgoing packet must be the status query.
#include "../src/drivers/drivers.h"

#include <cassert>
#include <cstdio>

namespace {

std::vector<std::vector<BYTE>> replies;
std::vector<std::vector<BYTE>> writes;
int opens = 0;
bool openOk = true, sendOk = true, getOk = true;

HidColl Collection() {
    HidColl c;
    c.path = L"cherry-tmr-test";
    c.vid = 0x046A;
    c.pid = 0x012F;
    c.iface = 2;
    c.caps.UsagePage = 0xFFFF;
    c.caps.Usage = 0x0002;
    c.caps.FeatureReportByteLength = 65;
    return c;
}

std::vector<BYTE> Reply(BYTE percent = 63) {
    // Actual capture: 00 00 3F 00 00 01 01 01 00 ...
    std::vector<BYTE> r(65, 0);
    r[2] = percent;
    r[5] = 1;
    r[6] = 1;
    r[7] = 1;
    return r;
}

PollContext Poll(std::vector<std::vector<BYTE>> frames, std::vector<HidColl> colls = { Collection() }) {
    replies = std::move(frames);
    writes.clear();
    opens = 0;
    PollContext ctx;
    ctx.colls = std::move(colls);
    PollCherryTmr(ctx);
    return ctx;
}

}  // namespace

bool HidDev::OpenFeatureOnly(const HidColl& c) {
    ++opens;
    if (!openOk) return false;
    c_ = c;
#ifdef _WIN32
    h_ = reinterpret_cast<HANDLE>(1);
#else
    fd_ = 1;
#endif
    return true;
}
void HidDev::Close() {
#ifdef _WIN32
    h_ = INVALID_HANDLE_VALUE;
#else
    fd_ = -1;
#endif
}
bool HidDev::SetFeature(const std::vector<BYTE>& data) {
    std::vector<BYTE> expected(65, 0);
    expected[1] = 0xF7;
    assert(data == expected);
    writes.push_back(data);
    return sendOk;
}
bool HidDev::GetFeature(BYTE reportId, std::vector<BYTE>& out) {
    assert(reportId == 0);
    if (!getOk || replies.empty()) return false;
    out = replies.front();
    replies.erase(replies.begin());
    return true;
}

int main() {
    auto ctx = Poll({ Reply() });
    assert(opens == 1 && writes.size() == 1 && ctx.out.size() == 1);
    assert(ctx.out[0].percent == 63 && !ctx.out[0].charging && !ctx.out[0].asleep);
    assert(ctx.out[0].name == L"CHERRY MX 8.2 TMR" && ctx.out[0].key == L"cherry:mx82tmr");
    assert(ctx.out[0].kind == DeviceKind::Keyboard && ctx.out[0].via == L"2.4 GHz receiver");
    assert(ctx.out[0].graceSec == 1800 && ctx.IsClaimed(0x046A, 0x012F));

    // Both endpoints are valid percentages, including a truly empty battery.
    ctx = Poll({ Reply(0) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 0);
    ctx = Poll({ Reply(100) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 100);

    // A shared-slot response still creates exactly one keyboard, never a phantom mouse.
    auto r = Reply(42);
    r[7] = 3;
    r[3] = 88;
    r[5] = 0;
    ctx = Poll({ r });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 42 && ctx.out[0].kind == DeviceKind::Keyboard);

    // Sleep/offline is not a new current percentage, but the receiver is handled.
    r = Reply(61);
    r[4] = 1;
    ctx = Poll({ r });
    assert(ctx.out.empty() && ctx.IsClaimed(0x046A, 0x012F));

    // Never interpret silence, invalid levels, echoed requests, RF boot or a mouse-only slot as charge.
    for (int scenario = 0; scenario < 9; ++scenario) {
        r = Reply();
        switch (scenario) {
        case 0: r.assign(65, 0); break;
        case 1: r[2] = 101; break;
        case 2: r[0] = 1; break;
        case 3: r.resize(9); break;
        case 4: r[7] = 2; break;
        case 5: r[9] = 1; break;
        case 6: r[4] = 2; break;
        case 7: r.assign(65, 0); r[1] = 0xF7; break;
        case 8: r[1] = 2; break;
        }
        ctx = Poll({ r, r, r });
        assert(ctx.out.empty() && writes.size() == 3 && !ctx.IsClaimed(0x046A, 0x012F));
    }

    // A stale/malformed reply from a concurrently running vendor app is retried within a fixed bound.
    ctx = Poll({ std::vector<BYTE>(65, 0), Reply(62) });
    assert(writes.size() == 2 && ctx.out.size() == 1 && ctx.out[0].percent == 62);
    ctx = Poll({});
    assert(writes.size() == 3 && ctx.out.empty());

    // Exact matching leaves older CHERRY protocols, cable devices, Bluetooth and bootloaders untouched.
    for (int scenario = 0; scenario < 9; ++scenario) {
        auto c = Collection();
        switch (scenario) {
        case 0: c.vid = 0x3151; break;
        case 1: c.pid = 0x012D; break;
        case 2: c.pid = 0x012E; break;
        case 3: c.pid = 0x0130; break;
        case 4: c.pid = 0x00EA; break;
        case 5: c.iface = 1; break;
        case 6: c.caps.UsagePage = 0xFF1C; break;
        case 7: c.caps.Usage = 1; break;
        case 8: c.caps.FeatureReportByteLength = 64; break;
        }
        ctx = Poll({ Reply() }, { c });
        assert(opens == 0 && writes.empty() && ctx.out.empty());
    }

    // Already handled devices are not queried again.
    ctx = {};
    ctx.colls = { Collection() };
    ctx.Claim(0x046A, 0x012F);
    opens = 0;
    writes.clear();
    PollCherryTmr(ctx);
    assert(opens == 0 && writes.empty() && ctx.out.empty());

    openOk = false;
    ctx = Poll({ Reply() });
    assert(opens == 1 && writes.empty() && ctx.out.empty());
    openOk = true;
    sendOk = false;
    ctx = Poll({ Reply() });
    assert(writes.size() == 1 && ctx.out.empty());
    sendOk = true;
    getOk = false;
    ctx = Poll({ Reply() });
    assert(writes.size() == 3 && ctx.out.empty());
    getOk = true;

    std::puts("CHERRY TMR driver tests passed");
}
