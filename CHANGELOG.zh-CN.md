# 本分支更新记录

## 2026-12-06：CHERRY 与迈从品牌配色

- CHERRY 使用樱桃红：深色任务栏 `#FF485C`，浅色任务栏 `#BE1836`。
- 迈从使用青绿色：深色任务栏 `#2DD4BF`，浅色任务栏 `#00786C`，与 CHERRY 红色、罗技蓝色区分。
- 通过驱动身份识别两个品牌，并支持 CHERRY 的 USB 品牌 ID、TMR 蓝牙名称及迈从名称后备识别。
- 中文菜单示例同步更新为“CHERRY 红、迈从青绿、Logitech 蓝”。
- 任务栏百分比、悬停卡片大号电量和托盘数字同步使用品牌颜色；低电量保留红色提醒，未知电量保持中性色。

## 2026-12-05：通用兼容增强与简体中文界面

- 标准 HID 后备读取新增 `85:64` 相对电量，修复电量与充电字段位于 Usage 范围中间时的漏读；支持有符号位宽和 64 位换算，拒绝超出描述符范围的无效电量。
- 依据已注明来源的公开 RongYuan F7 设备表，补充 7 个接收器 ID，通用列表由 81 个增至 88 个。
- 依据官方 M HUB 电量子协议，扩展迈从 X9 `3837:6045`、V9 TURBO `3837:600D`、TURBO+ `3837:600A`；新型号需要通过厂商 HID 页面和报告 `0x55` 双向描述符检查。新增硬件尚未逐台实测。
- 补充 153 条简体中文翻译，完善菜单、通知、读取时间、设备面板、统计和续航单位。
- 移除设备支持请求、支持项目、检查更新、自动更新及主程序内相关后台和安装助手入口。

2.4G 设备不存在统一电量协议。本次是标准字段与已知协议的兼容增强，不代表覆盖所有设备。具体 ID、协议出处与验证范围见 [兼容性说明](docs/compatibility.zh-CN.md)。

## 2026-12-05：CHERRY MX 8.2 Pro TMR / 迈从耳机 2.4G 电量适配

### 项目出处

- 原项目：[BatteryHub / Wireless-Device-Battery-Monitor](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)。
- 原作者及贡献者：krisgfx9 和上游项目贡献者；原项目完整提交历史和版权说明保留。
- 本次适配维护：[ssddxg](https://github.com/ssddxg)。
- 基准版本：上游提交 [`7a1953deeafa6214f113d00bb00c77d9d08c7b90`](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/commit/7a1953deeafa6214f113d00bb00c77d9d08c7b90)。
- 许可证：沿用 [GNU GPL v3 或更新版本](LICENSE)。

### 修复内容

1. **CHERRY MX 8.2 Pro TMR 2.4G 接收器 `046A:012F`**：新增独立驱动，在接口 2 的 `FFFF:0002` HID 集合读取 F7 状态；支持有效的 0% 电量，过滤空报文、无效电量、错误槽位和 RF boot 状态，保留原项目的睡眠宽限机制。
2. **迈从 V9 Pro 2 使用自报 R9 的接收器 `3837:6013`**：扩展现有 MC 电量驱动的设备表，使用官方 M HUB 的 `0x55 / 0x0B` 只读电量查询；原有 V9 Pro 2 `3837:6011` 的身份和协议保持兼容。
3. **报文校验与测试**：拒绝未知校验标志，新增 CHERRY TMR 与 MC 耳机的真实报文、离线、边界值和错误处理测试，并接入 Makefile。

### 验证结果

完整程序已在 Windows 实机编译和运行，三个设备通过 `--json` 同时返回有效电量：

| 设备 | 连接方式 | 本次验证读数 |
| --- | --- | --- |
| CHERRY MX 8.2 Pro TMR | 2.4G | 63%，与 MagCrate 一致 |
| 迈从 V9 Pro 2 / R9 接收器 | 2.4G | 76%，XOR 校验通过 |
| 罗技 PRO X SUPERLIGHT 2 SE | 罗技接收器 | 44%，原有功能正常 |

以下 5 项测试编译与运行均通过：`cherry_tmr_driver_test`、`mchose_headset_driver_test`、`cherry_driver_test`、`cherry_xtrfy_driver_test`、`mchose_v9pro_driver_test`。Windows 程序使用 MSYS2 UCRT64 GCC 16.2 编译，C++ 运行库静态链接；未进行完整充放电周期测试或 Linux 实机验证。

### 协议来源与范围

CHERRY F7 查询来自 MagCrate 的 `___dongleCheck24GStatusByF7` 实现，并与已有 RongYuan 状态帧核对。迈从设备映射和 MC 协议来自 [官方 M HUB 驱动脚本](https://cdn.mchose.com.cn/customPage/prod/assets/main-D9jQQxmj.js)。仅公开本次独立实现、协议说明与测试，不包含厂商驱动包。

蓝牙已能使用原项目功能，本次未修改。纯 USB 有线键盘电量未返回有效读数，因此未加入本次支持范围。CHERRY 充电标志尚未确认；本次保证已验证接收器的百分比读取。详细报文与接口见 [协议说明](docs/cherry-mx82-tmr-mchose.md)。
