<!--
  README.md
  SimpleHDA

  Created by laobamac on 2026/8/22.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

macOS Tahoe 及以上的 HDA 音频驱动

![Version](https://img.shields.io/badge/version-1.0.4-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)

**简体中文** · [English](README.en.md) · [下载](https://github.com/laobamac/SimpleHDA/releases)

</div>

内置 AppleALC 配置与 VoodooHDA 通用后端，只需 **Lilu → SimpleHDA**。支持 Intel / AMD x86_64、HAL 自动检测及 41 种设备名称语言。

| 模式 | 配置 |
| :--- | :--- |
| 原生 | 恢复 AppleHDA，使用适合硬件的 layout |
| 通用 | 添加 `-shdavd`，无需指定 layout |

## 安装

1. 下载并解压 `RELEASE` 包，将 `SimpleHDA.kext` 放入 `EFI/OC/Kexts`。
2. 在 OpenCore `Kernel → Add` 中按 **Lilu → SimpleHDA** 启用，需要 Lilu ≥ 1.7.1。
3. 设置 `Kernel → Quirks → DisableLinkeditJettison = true`，无需 `keepsyms=1`。
4. 原生模式保留有效 layout；通用模式添加 `-shdavd`，然后重启。

每包附有 OpenCore 条目示例、可选 HAL 安装包、许可证和 SHA-256 清单。HAL 仅用于原生模式，安装后自动启用，未安装时使用普通 IOAudio 路径。卸载：`sudo zsh Tools/uninstall_hal.zsh`，之后重启。

## 启动参数

| 参数 | 用途 |
| :--- | :--- |
| `shdaid=X` | 选择 layout，优先于 `alcid=X` |
| `-shdavd` | 启用内置通用 HDA 后端 |
| `-shdaoff` | 停用 SimpleHDA |
| `-shdahaloff` | 停用 HAL |
| `shda-lang=en` | 指定设备名称语言 |
| `-shdadbg` | 开启 Debug 版本日志 |

Layout 优先级：**有效的 `shdaid` → 有效的 `alcid` → 设备属性**。支持 DeviceProperties、SSDT 注入的 `layout-id`；`0` 不代表自动选择。通用模式可选用 layout 对应的 pin 和初始化配置。

设备名称默认跟随 NVRAM `prev-lang:kbd`，探测失败时使用简体中文；可用 `shda-lang=en`、`ja`、`zh_CN`、`zh_TW` 等覆盖。

## 驱动兼容

同次启用外置 AppleALC 时，SimpleHDA 继续恢复 AppleHDA，由外置 AppleALC 执行补丁，内置 ALC 跳过。此时即使设置 `-shdavd`，也优先使用原生协作模式；通过 `-alcoff` 停用的外置 AppleALC 不参与协作。

不要同时使用外置 VoodooHDA、其他 AppleHDA 恢复方案或根补丁。通用后端面向支持的 PCI HDA 控制器，不适用于 USB、蓝牙、SoundWire 或仅支持 DSP 的设备。

## 构建

需要完整 Xcode、Git 和 Python 3。

```zsh
zsh Tools/build.zsh
python3 Tools/package.py
```

产物位于 `Dist`。使用 Xcode：先运行 `zsh Tools/prepare.zsh`，再打开 `SimpleHDA.xcodeproj`。推送自动更新当前版本的 `alpha` 预发布；正式标签与 `Info.plist` 的版本一致。

已完成构建和离线检查，真机播放、录音、插孔切换与睡眠唤醒仍待验证。每包的 `Verification.json` 记录验证范围；IORegistry 的 `SimpleHDAState` 和 `SimpleHDAALCProvider` 可用于诊断。

## 致谢

[Lilu](https://github.com/acidanthera/Lilu) · [AppleALC](https://github.com/acidanthera/AppleALC) · [VoodooHDA](https://github.com/CloverHackyColor/VoodooHDA) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [XNU](https://github.com/apple-oss-distributions/xnu)

第三方许可见 [NOTICE](NOTICE.md)。Copyright © 2026 laobamac.
