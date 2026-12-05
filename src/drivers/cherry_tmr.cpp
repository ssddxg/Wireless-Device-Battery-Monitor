// CHERRY MX8.2 TMR on its 046A:012F receiver. This is the RongYuan F7 feature
// protocol, not the FF1C protocol used by older CHERRY wireless keyboards.
//
// MagCrate's read-only status request on interface 2, FFFF:0002 is:
//   [00 F7 00 ...] (65 bytes, report ID 0)
//   reply [00][can-read][keyboard %][mouse %][keyboard offline][mouse offline]
//         [can-send][slot mask: 1 keyboard, 2 mouse, 3 both][reserved][RF boot]...
// The exact device was hardware-tested: 00 00 3F 00 00 01 01 01 00 ... -> 63%.
// MagCrate supplies no measured cable battery value (it assigns 100 and hides it),
// so 046A:012D cable / 012E and 0130 bootloader interfaces are not queried here.
#include "drivers.h"

namespace {

constexpr USHORT kVid = 0x046A;
constexpr USHORT kPid = 0x012F;
constexpr size_t kReportLength = 65;

bool IsStatusReply(const std::vector<BYTE>& r) {
    // Slot type distinguishes a genuine status reply from an all-zero report or
    // the echoed F7 request. A zero-percent battery is valid and must survive.
    return r.size() == kReportLength && r[0] == 0 && r[1] <= 1 &&
           (r[7] == 1 || r[7] == 3) && r[2] <= 100 &&
           r[4] <= 1 && r[5] <= 1 && r[6] <= 1 && r[9] == 0;
}

bool QueryStatus(HidDev& d, std::vector<BYTE>& reply) {
    std::vector<BYTE> request(kReportLength, 0);
    request[1] = 0xF7;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (attempt) Sleep(20);
        if (!d.SetFeature(request)) return false;
        Sleep(10);
        if (d.GetFeature(0, reply) && IsStatusReply(reply)) return true;
    }
    return false;
}

}  // namespace

void PollCherryTmr(PollContext& ctx) {
    if (ctx.IsClaimed(kVid, kPid)) return;
    for (const HidColl* c : ctx.Find(kVid, kPid, [](const HidColl& c) {
             return c.iface == 2 && c.page() == 0xFFFF && c.usage() == 0x0002 &&
                    c.featLen() == kReportLength;
         })) {
        HidDev d;
        if (!d.OpenFeatureOnly(*c)) continue;
        std::vector<BYTE> reply;
        if (!QueryStatus(d, reply)) continue;
        ctx.Claim(kVid, kPid);
        if (reply[4] != 0) return;  // sleeping/offline; normal freshness grace keeps the last reading

        DeviceStatus s;
        s.key = L"cherry:mx82tmr";
        s.name = L"CHERRY MX 8.2 TMR";
        s.kind = DeviceKind::Keyboard;
        s.via = L"2.4 GHz receiver";
        s.percent = reply[2];
        // F7 carries no verified charging flag. In particular can-send is not charging.
        s.graceSec = 1800;
        ctx.Add(s, kVid, kPid);
        return;
    }
}
