// Exercise MCHOSE BLK / shared Turbo battery commands with recorded and simulated replies.
// Only the legacy 291D:385D capture comes from real hardware; no hardware is accessed by this test.
#include "../src/drivers/drivers.h"

#include <algorithm>
#include <cassert>
#include <cstdio>

namespace {
std::vector<std::vector<BYTE>> pending;
int opens = 0;
int writes = 0;
int reportChecks = 0;
bool openOk = true, writeOk = true, reportSupported = true;
std::wstring product = L"MCHOSE V9 PRO";

HidColl Collection(USHORT page = 0xFF90, USHORT usage = 0x0001, USHORT outLen = 65, USHORT inLen = 65) {
    HidColl c;
    c.path = L"mchose-v9pro";
    c.vid = 0x291D;
    c.pid = 0x385D;
    c.iface = 0;
    c.caps.UsagePage = page;
    c.caps.Usage = usage;
    c.caps.InputReportByteLength = inLen;
    c.caps.OutputReportByteLength = outLen;
    return c;
}

HidColl NewCollection(USHORT pid, USHORT page = 0xFF90, USHORT usage = 0x0001) {
    auto c = Collection(page, usage);
    c.vid = 0x3837;
    c.pid = pid;
    return c;
}

// Battery reply laid out the way the dongle sends it: report id, command, level, state.
std::vector<BYTE> Reply(BYTE level, BYTE state) {
    std::vector<BYTE> r(64, 0);
    r[0] = 0x55;
    r[1] = 0x65;
    r[2] = level;
    r[3] = state;
    return r;
}

PollContext PollCollections(std::vector<std::vector<BYTE>> replies, std::vector<HidColl> colls) {
    pending = std::move(replies);
    opens = writes = reportChecks = 0;
    PollContext ctx;
    ctx.colls = std::move(colls);
    PollMchoseV9Pro(ctx);
    return ctx;
}

PollContext Poll(std::vector<std::vector<BYTE>> replies, const HidColl& c = Collection()) {
    return PollCollections(std::move(replies), { c });
}
}  // namespace

// Stand-ins for the Win32 HID transport. The production driver is linked unchanged.
bool HidDev::Open(const HidColl& c) {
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
#ifdef _WIN32
bool HidDev::HasInputOutputReport(BYTE reportId) const {
    assert(reportId == 0x55);
    ++reportChecks;
    return reportSupported;
}
#endif
void HidDev::Close() {
#ifdef _WIN32
    h_ = INVALID_HANDLE_VALUE;
#else
    fd_ = -1;
#endif
}
// The scripted replies stand for what the dongle will answer next, so there is nothing stale to drop.
void HidDev::Flush() {}
bool HidDev::Write(const std::vector<BYTE>& data, int) {
    // The only frame this driver may send: the read-only BLK battery query, zero padded to the
    // 64-byte report (the transport pads; the driver passes the three meaningful bytes).
    const std::vector<BYTE> expected = { 0x55, 0x65, 0x01 };
    assert(data.size() == expected.size());
    assert(std::equal(expected.begin(), expected.end(), data.begin()));
    ++writes;
    return writeOk;
}
int HidDev::Read(std::vector<BYTE>& out, int timeoutMs) {
    assert(timeoutMs > 0 && timeoutMs <= 1000);
    if (pending.empty()) return -1;
    out = pending.front();
    pending.erase(pending.begin());
    return (int)out.size();
}
std::wstring HidProduct(const HidColl&) { return product; }
std::wstring Hex4(USHORT v) {
    wchar_t text[8];
    swprintf(text, 8, L"%04X", v);
    return text;
}
int Clamp100(int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }

int main() {
    // Discharging: what a real V9 PRO dongle answered (55 65 28 02 = 40%).
    auto ctx = Poll({ Reply(40, 2) });
    assert(ctx.out.size() == 1 && ctx.IsClaimed(0x291D, 0x385D));
    {
        const auto& s = ctx.out[0];
        assert(s.percent == 40 && s.connected && !s.charging && !s.full && !s.asleep);
        assert(s.name == L"MCHOSE V9 PRO" && s.key == L"mchose:v9pro1");
        assert(s.kind == DeviceKind::Headset && s.via == L"2.4 GHz receiver" && s.graceSec == 1800);
        assert(writes == 1);  // one reply is enough, no retries
    }

    // Charging.
    ctx = Poll({ Reply(55, 3) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 55 && ctx.out[0].charging && !ctx.out[0].full);

    // Fully charged.
    ctx = Poll({ Reply(100, 4) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 100 && ctx.out[0].full && !ctx.out[0].charging);

    // Headset switched off or asleep: the dongle still answers, so the entry stays but keeps its
    // last value instead of showing a bogus 0%.
    ctx = Poll({ Reply(0, 26) });
    assert(ctx.out.size() == 1 && ctx.out[0].asleep && ctx.out[0].percent == -1);

    // Unrelated traffic on the same collection is ignored, the query is retried within the deadline.
    ctx = Poll({ std::vector<BYTE>(64, 0), Reply(12, 2) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 12 && writes == 1);

    // Nothing answers (headset off, receiver idle): nothing is reported and the id stays unclaimed.
    ctx = Poll({});
    assert(ctx.out.empty() && !ctx.IsClaimed(0x291D, 0x385D));

    // A different collection layout on the same id is not this protocol (e.g. the FF21 interface).
    ctx = Poll({ Reply(40, 2) }, Collection(0xFF21, 0x0001));
    assert(ctx.out.empty() && !ctx.IsClaimed(0x291D, 0x385D));

    // A level above 100 is rejected as a malformed frame.
    ctx = Poll({ Reply(120, 2) });
    assert(ctx.out.empty());

    // The request echoed back (state 0) and unknown state codes are not battery measurements.
    ctx = Poll({ { 0x55, 0x65, 40 }, Reply(1, 0), Reply(50, 255), Reply(0, 2) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 0 && writes == 1);

    // The historical exact collection still matches without the new Windows descriptor check.
    assert(reportChecks == 0);
    ctx = Poll({ Reply(40, 2) }, Collection(0xFF07, 0x0222));
    assert(ctx.out.empty() && opens == 0 && writes == 0);

#ifdef _WIN32
    // Official M HUB maps X9 to BLK and Turbo/Turbo+ to the same read-only battery subset.
    // These synthetic reports exercise protocol compatibility; those models are not hardware-tested.
    struct Model { USHORT pid; const wchar_t* key; const wchar_t* name; };
    const Model models[] = {
        { 0x6045, L"mchose:x9", L"MCHOSE X9" },
        { 0x600D, L"mchose:v9turbo", L"MCHOSE V9 TURBO" },
        { 0x600A, L"mchose:v9turboplus", L"MCHOSE V9 TURBO+" },
    };
    product.clear();
    for (const auto& model : models) {
        ctx = Poll({ Reply(58, 2) }, NewCollection(model.pid));
        assert(ctx.out.size() == 1 && ctx.out[0].key == model.key && ctx.out[0].name == model.name);
        assert(ctx.out[0].percent == 58 && !ctx.out[0].charging && !ctx.out[0].asleep);
        assert(ctx.IsClaimed(0x3837, model.pid) && reportChecks == 1 && writes == 1);

        ctx = Poll({ Reply(20, 3) }, NewCollection(model.pid, 0xFF07, 0x0222));
        assert(ctx.out.size() == 1 && ctx.out[0].charging && ctx.out[0].percent == 20);
        ctx = Poll({ Reply(100, 4) }, NewCollection(model.pid));
        assert(ctx.out.size() == 1 && ctx.out[0].full);
        ctx = Poll({ Reply(255, 26) }, NewCollection(model.pid));
        assert(ctx.out.size() == 1 && ctx.out[0].asleep && ctx.out[0].percent == -1);
    }

    // Known IDs cannot send anything through a collection without descriptor-declared report 55.
    reportSupported = false;
    ctx = Poll({ Reply(50, 2) }, NewCollection(0x6045));
    assert(ctx.out.empty() && opens == 1 && reportChecks == 1 && writes == 0);
    reportSupported = true;

    // Consumer/keyboard and undersized collections are rejected before opening the device.
    for (const auto& c : { NewCollection(0x600D, 0x000C, 1), NewCollection(0x6045, 1, 6) }) {
        ctx = Poll({ Reply(50, 2) }, c);
        assert(ctx.out.empty() && opens == 0 && writes == 0);
    }
    auto small = NewCollection(0x600A);
    small.caps.OutputReportByteLength = 16;
    ctx = Poll({ Reply(50, 2) }, small);
    assert(ctx.out.empty() && opens == 0 && writes == 0);
    small = NewCollection(0x600D);
    small.caps.InputReportByteLength = 16;
    ctx = Poll({ Reply(50, 2) }, small);
    assert(ctx.out.empty() && opens == 0 && writes == 0);

    // Wired G9/K20, the Turbo+ dock, MC receivers and unrelated vendor products remain untouched.
    for (USHORT pid : { 0x6008, 0x8080, 0x60C6, 0x6011, 0x6013, 0xFFFF }) {
        ctx = Poll({ Reply(50, 2) }, NewCollection(pid));
        assert(ctx.out.empty() && opens == 0 && writes == 0);
    }
    auto wrongVendor = NewCollection(0x6045);
    wrongVendor.vid = 0x291D;
    ctx = Poll({ Reply(50, 2) }, wrongVendor);
    assert(ctx.out.empty() && opens == 0 && writes == 0);

    // Separate models remain separate identities, even when several receivers are connected.
    ctx = PollCollections({ Reply(10, 2), Reply(20, 2), Reply(30, 2), Reply(40, 2) },
        { NewCollection(0x600A), Collection(), NewCollection(0x6045), NewCollection(0x600D) });
    assert(ctx.out.size() == 4 && writes == 4 && reportChecks == 3);
    assert(ctx.out[0].key == L"mchose:v9pro1" && ctx.out[1].key == L"mchose:x9");
    assert(ctx.out[2].key == L"mchose:v9turbo" && ctx.out[3].key == L"mchose:v9turboplus");

    // An already-claimed receiver is untouched, so it cannot interfere with another driver.
    PollContext claimed;
    claimed.colls = { NewCollection(0x6045) };
    claimed.Claim(0x3837, 0x6045);
    opens = writes = reportChecks = 0;
    PollMchoseV9Pro(claimed);
    assert(claimed.out.empty() && opens == 0 && writes == 0 && reportChecks == 0);

    openOk = false;
    ctx = Poll({ Reply(50, 2) }, NewCollection(0x6045));
    assert(ctx.out.empty() && writes == 0 && reportChecks == 0);
    openOk = true;
    writeOk = false;
    ctx = Poll({ Reply(50, 2) }, NewCollection(0x600D));
    assert(ctx.out.empty() && writes == 1);
    writeOk = true;
#endif

    puts("MCHOSE BLK and shared Turbo battery driver tests passed");
    return 0;
}
