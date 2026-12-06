<!--
  README.md
  SimpleHDA

  Created by laobamac on 2026/8/22.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

**macOS Tahoe 及以上的 HDA 音频驱动**

![Version](https://img.shields.io/badge/version-1.0.4-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)
![OpenCore](https://img.shields.io/badge/boot-OpenCore-16a34a)

**简体中文** · [English](README.en.md)

OpenCore 注入 · 原生配置 / 通用驱动 · HAL 自动检测 · 设备名称本地化

</div>

---

内置 AppleALC 配置与 VoodooHDA 通用后端，只需 **Lilu → SimpleHDA**。支持 Intel / AMD x86_64、HAL 自动检测及 41 种设备名称语言。

| 模式 | 配置 |
| :--- | :--- |
| 原生 | 恢复 AppleHDA，使用适合硬件的 layout |
| 通用 | 添加 `-shdavd`，无需指定 layout |

## 要求

| 项目 | 要求 |
| :--- | :--- |
| 系统 | macOS Tahoe 及以上，当前内核边界 Darwin 25–27 |
| 架构 | Intel / AMD x86_64 |
| 引导 | OpenCore，启用 `DisableLinkeditJettison` |
| 依赖 | Lilu ≥ 1.7.1 |

## 安装

1. 下载并解压 `RELEASE` 包，将 `SimpleHDA.kext` 放入 `EFI/OC/Kexts`。
2. 在 OpenCore `Kernel → Add` 中按 **Lilu → SimpleHDA** 启用，需要 Lilu ≥ 1.7.1。
3. 设置 `Kernel → Quirks → DisableLinkeditJettison = true`，无需 `keepsyms=1`。
4. 原生模式保留有效 layout；通用模式添加 `-shdavd`，然后重启。

每包附有 OpenCore 条目示例、可选 HAL 安装包、许可证和 SHA-256 清单。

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

<details>
<summary>shda-lang 支持的语言（41 种）</summary>

默认自动读取 NVRAM `prev-lang:kbd` 中的语言。优先级：**有效的 `shda-lang` → NVRAM 语言 → `zh_CN`**。例如 `shda-lang=ja` 强制使用日语，修改后重启生效。

`prev-lang:kbd` 可能由 OpenCore 固定，与登录用户的语言设置不同；此时可通过 `shda-lang` 指定。

| 值 | 语言 |
| :--- | :--- |
| `ar` | 阿拉伯语 |
| `ca` | 加泰罗尼亚语 |
| `cs` | 捷克语 |
| `da` | 丹麦语 |
| `de` | 德语 |
| `el` | 希腊语 |
| `en` | 英语 |
| `en_AU` | 英语（澳大利亚） |
| `en_GB` | 英语（英国） |
| `es` | 西班牙语 |
| `es_419` | 西班牙语（拉丁美洲） |
| `es_US` | 西班牙语（美国） |
| `fi` | 芬兰语 |
| `fr` | 法语 |
| `fr_CA` | 法语（加拿大） |
| `he` | 希伯来语 |
| `hi` | 印地语 |
| `hr` | 克罗地亚语 |
| `hu` | 匈牙利语 |
| `id` | 印度尼西亚语 |
| `it` | 意大利语 |
| `ja` | 日语 |
| `ko` | 韩语 |
| `ms` | 马来语 |
| `nl` | 荷兰语 |
| `no` | 挪威语 |
| `pl` | 波兰语 |
| `pt_BR` | 葡萄牙语（巴西） |
| `pt_PT` | 葡萄牙语（葡萄牙） |
| `ro` | 罗马尼亚语 |
| `ru` | 俄语 |
| `sk` | 斯洛伐克语 |
| `sl` | 斯洛文尼亚语 |
| `sv` | 瑞典语 |
| `th` | 泰语 |
| `tr` | 土耳其语 |
| `uk` | 乌克兰语 |
| `vi` | 越南语 |
| `zh_CN` | 简体中文（探测失败时使用） |
| `zh_HK` | 繁体中文（香港） |
| `zh_TW` | 繁体中文（台湾） |

值不区分大小写，`-` 与 `_` 等价，例如 `zh-CN` 与 `zh_CN`。

中文别名：`zh-Hans`、`zh-Hans-CN` → `zh_CN`；`zh-Hant`、`zh-Hant-TW` → `zh_TW`；`zh-Hant-HK` → `zh_HK`。

区域值未匹配时会尝试基础语言，例如 `en_US` → `en`、`ja_JP` → `ja`。无效的启动参数不覆盖自动探测结果。

</details>

## 驱动兼容

同次启用外置 AppleALC 时，SimpleHDA 继续恢复 AppleHDA，由外置 AppleALC 执行补丁，内置 ALC 跳过。此时即使设置 `-shdavd`，也优先使用原生协作模式；通过 `-alcoff` 停用的外置 AppleALC 不参与协作。

不要同时使用外置 VoodooHDA、其他 AppleHDA 恢复方案或根补丁。通用后端面向支持的 PCI HDA 控制器，不适用于 USB、蓝牙、SoundWire 或仅支持 DSP 的设备。

## HAL

HAL 仅用于原生模式，为 CoreAudio 提供 AppleHDA 专用属性与控制接口。驱动自动检测：**已安装就启用，未安装就使用普通 IOAudio 路径**。两种情况都无需设置开关。

安装包将原版签名插件放在：

```text
/Library/Audio/Plug-Ins/SimpleHDA/AppleHDAHALPlugIn.bundle
```

安装或卸载后重启即可，无需挂载 EFI。卸载命令：

```zsh
sudo zsh Tools/uninstall_hal.zsh
```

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

第三方组件及许可见 [NOTICE](NOTICE.md)。

<div align="center">

Copyright © 2026 **laobamac**. All rights reserved.

</div>
