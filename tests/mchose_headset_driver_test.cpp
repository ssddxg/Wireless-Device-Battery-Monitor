// Exercise the production MC headset driver with simulated reports, without hardware access.
#include "../src/drivers/drivers.h"

#include <cassert>
#include <cstdio>

namespace {
std::vector<std::vector<BYTE>> pending;
int opens = 0, writes = 0;
bool openOk = true, writeOk = true;
std::wstring product;

HidColl Collection(USHORT pid = 0x6013) {
    HidColl c;
    c.path = L"mchose-mc-headset";
    c.vid = 0x3837;
    c.pid = pid;
    c.caps.UsagePage = 0xFF07;
    c.caps.Usage = 0x0222;
    c.caps.InputReportByteLength = 64;
    c.caps.OutputReportByteLength = 64;
    return c;
}

std::vector<BYTE> Battery(BYTE level, bool charging = false, bool online = true,
                          bool notify = false, bool checksum = false) {
    std::vector<BYTE> r(64, 0);
    r[0] = 0x55;
    r[1] = 0xAA;
    r[2] = 1;
    r[3] = checksum ? 1 : 0;
    r[4] = 3;  // sub-command plus the two-byte battery body
    r[6] = notify ? 4 : 1;
    r[7] = notify ? 0x22 : 0x0B;
    r[8] = online ? 1 : 0;
    r[9] = level | (charging ? 0x80 : 0);
    if (checksum)
        for (size_t i = 3; i <= 9; ++i) r[10] ^= r[i];
    return r;
}

PollContext Poll(std::vector<std::vector<BYTE>> replies, std::vector<HidColl> colls = { Collection() }) {
    pending = std::move(replies);
    opens = writes = 0;
    PollContext ctx;
    ctx.colls = std::move(colls);
    PollMchoseHeadset(ctx);
    return ctx;
}
}  // namespace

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
void HidDev::Close() {
#ifdef _WIN32
    h_ = INVALID_HANDLE_VALUE;
#else
    fd_ = -1;
#endif
}
void HidDev::Flush() {}
bool HidDev::Write(const std::vector<BYTE>& data, int) {
    // This read-only battery request is the only command allowed by this driver.
    const std::vector<BYTE> expected = { 0x55, 0xAA, 1, 0, 1, 0, 1, 0x0B, 0 };
    assert(data == expected);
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

int main() {
    // Captured from the user's 3837:6013 receiver: online, 76%, discharging, valid XOR checksum.
    std::vector<BYTE> captured = { 0x55, 0xAA, 0x01, 0x01, 0x03, 0x00, 0x01, 0x0B, 0x01, 0x4C, 0x45 };
    captured.resize(64, 0);
    auto live = Poll({ captured });
    assert(live.out.size() == 1 && live.out[0].percent == 76 && !live.out[0].charging && !live.out[0].asleep);

    auto ctx = Poll({ Battery(80) });
    assert(opens == 1 && writes == 1 && ctx.out.size() == 1);
    const auto& r9 = ctx.out.front();
    assert(r9.percent == 80 && !r9.charging && !r9.asleep);
    assert(r9.key == L"mchose:r9" && r9.name == L"MCHOSE R9");
    assert(r9.kind == DeviceKind::Headset && r9.via == L"2.4 GHz receiver");
    assert(ctx.IsClaimed(0x3837, 0x6013));

    // The V9 Pro 2 retains its name, key, and transport behavior.
    ctx = Poll({ Battery(100, true) }, { Collection(0x6011) });
    assert(ctx.out.size() == 1 && ctx.out[0].key == L"mchose:v9pro2");
    assert(ctx.out[0].name == L"MCHOSE V9 Pro 2" && ctx.out[0].percent == 100 && ctx.out[0].charging);
    assert(ctx.IsClaimed(0x3837, 0x6011));

    // Valid notifications and XOR-checked frames are accepted as well as direct replies.
    product = L"MCHOSE R9";
    ctx = Poll({ Battery(25, true, true, true, true) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 25 && ctx.out[0].charging);
    product.clear();

    // An offline reply does not turn a stale or missing measurement into 0%.
    ctx = Poll({ Battery(0, false, false) });
    assert(ctx.out.size() == 1 && ctx.out[0].asleep && ctx.out[0].percent == -1);

    // Both different models can coexist without sharing an identity or claiming the other model.
    ctx = Poll({ Battery(40), Battery(60) }, { Collection(0x6013), Collection(0x6011) });
    assert(ctx.out.size() == 2 && writes == 2);
    assert(ctx.out[0].key != ctx.out[1].key);
    assert(ctx.out[0].percent == 40 && ctx.out[1].percent == 60);

    // Ignore unrelated, truncated, out-of-range, wrong-checksum, and impossible-length reports.
    auto wrongReport = Battery(10);
    wrongReport[0] = 0x54;
    auto wrongCommand = Battery(10);
    wrongCommand[7] = 0x0C;
    auto wrongCheck = Battery(10, false, true, false, true);
    wrongCheck[10] ^= 1;
    auto wrongLength = Battery(10);
    wrongLength[4] = 255;
    auto wrongFlags = Battery(10);
    wrongFlags[3] = 2;  // neither an unchecked frame nor the supported XOR-checksum flag
    auto shortReport = Battery(10);
    shortReport.resize(10);  // checksum byte missing
    ctx = Poll({ wrongReport, wrongCommand, wrongCheck, wrongLength, wrongFlags, shortReport, Battery(101), Battery(0) });
    assert(ctx.out.size() == 1 && ctx.out[0].percent == 0 && writes == 1);

    // A silent or malformed-only receiver stays unclaimed so other fallbacks may run.
    ctx = Poll({ wrongCheck });
    assert(ctx.out.empty() && !ctx.IsClaimed(0x3837, 0x6013));
    assert(Poll({}).out.empty());

    // Exact known product ids and the vendor battery collection are required before any write.
    auto c = Collection(0x6012);
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);
    c = Collection();
    c.caps.UsagePage = 0xFF90;
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);
    c = Collection();
    c.caps.Usage = 1;
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);
    c = Collection();
    c.caps.OutputReportByteLength = 63;
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);
    c = Collection();
    c.caps.InputReportByteLength = 63;
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);
    c = Collection();
    c.vid = 0x3838;
    assert(Poll({ Battery(50) }, { c }).out.empty() && opens == 0 && writes == 0);

    // Already claimed devices, open failures and write failures must cause no bogus reading.
    PollContext claimed;
    claimed.colls = { Collection() };
    claimed.Claim(0x3837, 0x6013);
    opens = writes = 0;
    PollMchoseHeadset(claimed);
    assert(claimed.out.empty() && opens == 0 && writes == 0);
    openOk = false;
    assert(Poll({ Battery(50) }).out.empty() && writes == 0);
    openOk = true;
    writeOk = false;
    assert(Poll({ Battery(50) }).out.empty() && writes == 1);
    writeOk = true;

    puts("MCHOSE MC headset driver tests passed");
}
