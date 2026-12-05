# CHERRY MX 8.2 TMR and MCHOSE shared R9 receiver

This change adds Windows 2.4 GHz battery support for two hardware-tested devices:

| Device | USB ID | Battery collection | Confirmed reading |
| --- | --- | --- | --- |
| CHERRY MX 8.2 Pro TMR | `046A:012F` | Interface 2, `FFFF:0002`, feature length 65 | 63%, matching MagCrate |
| MCHOSE V9 Pro 2 with a receiver identifying itself as R9 | `3837:6013` | `FF07:0222`, input/output length 64 | 76%, valid XOR checksum |

The receiver's product name is used for MCHOSE, so this particular V9 Pro 2 may appear as **MCHOSE R9**. BatteryHub's existing Rename action can change the displayed name. The already-supported `3837:6011` V9 Pro 2 keeps its existing identity.

## CHERRY protocol

This TMR receiver uses RongYuan status framing, unlike the older CHERRY `FF1C:0092` driver. The installed MagCrate implementation (`___dongleCheck24GStatusByF7`) sends a read-only feature query:

```text
TX 00 F7 00 ...                  (65 bytes including report ID 0)
RX 00 00 3F 00 00 01 01 01 00 ...
```

The response contains keyboard percentage at byte 2, keyboard offline flag at byte 4, and slot type at byte 7 (1 = keyboard, 2 = mouse, 3 = both). Zero percent is valid. Empty/echoed frames, invalid levels/flags, mouse-only slots, and RF boot responses are rejected. This driver never changes settings or routes commands to the paired keyboard.

Only the exact receiver ID and collection are queried. The USB cable `046A:012D` and bootloader IDs `012E`/`0130` are deliberately excluded. In testing, cable mode returned an all-zero F7 response and did not answer the two known CHERRY `1A` status queries. MagCrate itself assigns a fixed 100 in cable mode and hides that battery display; this is not evidence of a measured percentage.

The keyboard's Bluetooth mode already works through the existing Windows battery provider and is unchanged.

## MCHOSE protocol

The official [M HUB product/protocol bundle](https://cdn.mchose.com.cn/customPage/prod/assets/main-D9jQQxmj.js) maps R9 `3837:6013` to the same MC protocol and report ID `0x55` as the existing V9 Pro 2 driver. Only the product allowlist and model identity need to be extended.

```text
TX 55 AA 01 00 01 00 01 0B 00 ... (64 bytes after HID padding)
RX 55 AA 01 01 03 00 01 0B 01 4C 45 ...
```

The captured response means online, 76%, discharging, with a valid XOR checksum. Existing notifications and charging-bit decoding also apply. Invalid checksum flags and malformed frames are rejected. Only the existing read-battery command is sent.

Bluetooth already displays battery through Windows and is unchanged. USB audio battery support was not requested in the final scope.

## Validation

The two new driver tests use the actual captures above and synthetic cases for empty/invalid reports, 0/100%, wrong collections, offline devices, retries, and I/O failures. Existing CHERRY keyboard, CHERRY XTRFY and first-generation MCHOSE headset tests provide regression coverage. Both new tests are included in the root Makefile's `test` recipe.

Windows build scripts and CMake discover all driver `.cpp` files automatically. Build normally with `build.bat` (MinGW-w64), or `build-msvc.bat` (Visual Studio C++).
