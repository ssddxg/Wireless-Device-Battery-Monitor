// MCHOSE wireless headsets sharing the read-only BLK battery exchange on their 2.4 GHz
// dongles. V9 / V9 PRO / S9 PRO / G9 PRO use VID 291D PID 385D (Sonix/CMedia BLK; a USB audio card
// with a vendor HID interface). The V9 PRO dongle answers on the FF90:0001 collection (65-byte
// reports, report id 0x55):
//   request (64 bytes with the report id): [55][65][01][00 x61]  (read-only battery query)
//   reply:   [55][65][level][state] with state 2 = discharging, 3 = charging, 4 = full,
//            26 (0x1A) = headset off/asleep; the headset also pushes the same frame shape
//            (report id 0x55, byte 1 = 0x65) as an unsolicited battery notification.
// Protocol from MCHOSE's own M HUB web driver (cdn.mchose.com.cn customPage/prod/assets
// main-DIt5vAcV.js: AUDIO_PROTOCOL_PROFILE.BLK, BLK_BATTERY_REPORT_ID = 85,
// BLK_BATTERY_COMMAND_ID = 101, audio.blk.readBattery, parseBatteryResponse), registered there for
// "MCHOSE V9 PRO--10525--14429" (10525 = 0x291D, 14429 = 0x385D). Confirmed on a real MCHOSE V9 PRO
// dongle: the FF90 collection answered 55 65 28 02 = 40%, discharging.
//
// The current official M HUB bundle (main-D9jQQxmj.js) also explicitly maps X9 (3837:6045) to BLK,
// and V9 TURBO (3837:600D) / TURBO+ (3837:600A) to V9_TURBO. Their battery subset is byte-identical:
// createReadBatteryCommand emits report 55, payload 65 01 padded to 63 bytes, and parseBatteryReport
// decodes 65 <percent> <state> with the same 2/3/4/26 states. No other BLK/Turbo command is sent here.
// Those three receivers are protocol-verified but not hardware-tested. Their collection usages are
// not pinned by M HUB, so Windows must confirm report 55 exists for BOTH input and output on a
// vendor-defined collection before the query. Wired products and the 6008 charging dock are excluded.
#include "drivers.h"

namespace {

struct Model {
    USHORT vid, pid;
    const wchar_t* key;
    const wchar_t* name;
    bool legacyCollection;
};
constexpr Model kModels[] = {
    { 0x291D, 0x385D, L"mchose:v9pro1", L"MCHOSE V9 PRO", true },
    { 0x3837, 0x6045, L"mchose:x9", L"MCHOSE X9", false },
    { 0x3837, 0x600D, L"mchose:v9turbo", L"MCHOSE V9 TURBO", false },
    { 0x3837, 0x600A, L"mchose:v9turboplus", L"MCHOSE V9 TURBO+", false },
};
constexpr BYTE kReportId = 0x55;
constexpr BYTE kReadBattery = 0x65;
constexpr BYTE kStateDischarge = 2;
constexpr BYTE kStateCharging = 3;
constexpr BYTE kStateFull = 4;
constexpr BYTE kStateSleep = 26;

enum class Reply { None, Off, Level };

// One input report (r[0] = report ID) carrying the BLK battery frame, queried or pushed.
Reply ParseBattery(const std::vector<BYTE>& r, int& percent, bool& charging, bool& full) {
    if (r.size() < 4 || r[0] != kReportId || r[1] != kReadBattery) return Reply::None;
    const BYTE state = r[3];
    if (state == kStateSleep) return Reply::Off;
    if (state != kStateDischarge && state != kStateCharging && state != kStateFull) return Reply::None;
    percent = r[2];
    charging = state == kStateCharging;
    full = state == kStateFull;
    return percent <= 100 ? Reply::Level : Reply::None;
}

Reply QueryBattery(const HidColl& c, bool verifyReport, int& percent, bool& charging, bool& full) {
    HidDev d;
    if (!d.Open(c)) return Reply::None;
#ifdef _WIN32
    if (verifyReport && !d.HasInputOutputReport(kReportId)) return Reply::None;
#else
    // No collection layout has been hardware-verified for these newer receivers on Linux.
    if (verifyReport) return Reply::None;
#endif
    d.Flush();
    if (!d.Write({kReportId, kReadBattery, 0x01})) return Reply::None;  // zero-padded to 64 bytes

    std::vector<BYTE> r;
    ULONGLONG end = GetTickCount64() + 1000;
    while ((LONGLONG)end - (LONGLONG)GetTickCount64() > 0) {
        int left = (int)((LONGLONG)end - (LONGLONG)GetTickCount64());
        if (d.Read(r, left) < 0) break;
        Reply got = ParseBattery(r, percent, charging, full);
        if (got != Reply::None) return got;
    }
    return Reply::None;
}

}  // namespace

void PollMchoseV9Pro(PollContext& ctx) {
    for (const Model& model : kModels) {
        if (ctx.IsClaimed(model.vid, model.pid)) continue;
        for (const HidColl* c : ctx.Find(model.vid, model.pid, [&](const HidColl& c) {
                 if (c.outLen() < 64 || c.inLen() < 64) return false;
                 return model.legacyCollection ? c.page() == 0xFF90 && c.usage() == 0x0001 : c.page() >= 0xFF00;
             })) {
            int pct = -1;
            bool chg = false, full = false;
            Reply got = QueryBattery(*c, !model.legacyCollection, pct, chg, full);
            if (got == Reply::None) continue;

            DeviceStatus s;
            s.key = model.key;
            s.name = HidProduct(*c);
            if (s.name.empty()) s.name = model.name;
            s.kind = DeviceKind::Headset;
            s.via = L"2.4 GHz receiver";
            if (got == Reply::Off) {
                s.asleep = true;  // the dongle answered, the headset is off or asleep: keep the last value
            } else {
                s.percent = pct;
                s.charging = chg;
                s.full = full;
            }
            s.graceSec = 1800;
            ctx.Add(s, model.vid, model.pid);
            break;
        }
    }
}
