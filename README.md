<!--
  README.md
  SimpleHDA

  Created by laobamac on 2026/8/22.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

**macOS Tahoe 及以上的双后端 HDA 音频驱动**

![Version](https://img.shields.io/badge/version-1.0.4-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)
![OpenCore](https://img.shields.io/badge/boot-OpenCore-16a34a)

**简体中文** · [English](README.en.md)

OpenCore 注入 · 原生配置 / 通用驱动 · HAL 自动检测 · 设备名称本地化

</div>

---

SimpleHDA 默认恢复原版 AppleHDA，并内置 AppleALC 核心和完整 codec 配置资源。通过 `shdaid=X`、兼容的 `alcid=X` 或设备属性选择 layout。添加 `-shdavd` 可切换到内置 VoodooHDA 通用后端。EFI 中只需配置 **Lilu → SimpleHDA**，无需另外加载 AppleALC 或 VoodooHDA。

原生模式优先使用系统已有的 `OSvKernDSPLib` 和 `vecLib`，缺少时从 `SimpleHDA.kext` 内存加载。通用模式直接驱动 HDA 控制器并使用系统 IOAudioFamily，不加载 AppleHDA/DSP 载荷，也不需要 Apple 专用 HAL。

## 要求

| 项目 | 要求 |
| :--- | :--- |
| 系统 | macOS Tahoe 26 起；当前内核版本边界为 Darwin 25–27 |
| 架构 | Intel / AMD x86_64 |
| 引导 | OpenCore，启用 `Kernel → Quirks → DisableLinkeditJettison` |
| 依赖 | Lilu ≥ 1.7.1 |
| 配置 | 原生模式：有效的 `shdaid` / `alcid` / `layout-id`；通用模式：`-shdavd` |

## 安装

1. 在 [Releases](https://github.com/laobamac/SimpleHDA/releases) 下载并解压 `RELEASE` 包，将 `SimpleHDA.kext` 放入 `EFI/OC/Kexts`。
2. 在 `Kernel → Add` 添加驱动，顺序为 **Lilu → SimpleHDA**。包内附有 `OpenCore-Kernel-Add.plist` 条目示例。
3. 确认 `Kernel → Quirks → DisableLinkeditJettison` 为 `true`，原生模式保留这台机器原先有效的 layout 和 ACPI 配置；通用模式添加 `-shdavd`。
4. 可选：安装 `SimpleHDA-HAL-1.0.4.pkg`。
5. 重启。

同时启用外置 AppleALC 时，SimpleHDA 继续恢复 AppleHDA、DSP 和资源服务，由外置 AppleALC 执行控制器、codec、layout 和 pin 补丁；内置 ALC 的属性、补丁和 entitlement 回调全部跳过。选择依据是外置模块已加载且已进入启动状态，并且未指定 `-alcoff`。该选择在 Lilu 开始分发驱动补丁前完成，不依赖 SimpleHDA 与 AppleALC 的配置先后顺序。外置版本仍须支持当前系统及所选 codec/layout。AppleALCU 采用相同协作方式，其自身功能范围仍为数字音频。

若此时还设置了 `-shdavd`，优先使用原生协作路径，避免已启动的外置 ALC 与通用后端混用。`shdaid` / `alcid` 的有效覆盖值会在恢复栈注册前写入模拟音频控制器的 `alc-layout-id`。只有未加载或通过 `-alcoff` 停用的 AppleALC，不会让 SimpleHDA 放弃内置后端。IORegistry 的 `SimpleHDAALCProvider` 显示 `embedded`、`not-applicable` 或外置模块标识；`SimpleHDABackendRequested` 与 `SimpleHDABackend` 分别记录请求和实际使用的后端。

外置 VoodooHDA 仍属于独立硬件驱动冲突：启动、System KC 就绪和注册前发现它时，SimpleHDA 停止自身音频初始化。选定补丁提供方后再加载其他 AppleALC/AppleALCU，以及恢复栈接管后加载外置 VoodooHDA，会被加载入口拒绝；不会在运行中切换补丁提供方。检查与注册使用同一把内核 kext 锁，部分注册失败也保留保护。通用后端在 probe 和硬件初始化前检查控制器是否已被打开或已有 AppleHDA、AppleGFXHDA、VoodooHDA 客户端。

冲突信息保存在 `SimpleHDAConflictDriver` 和 `SimpleHDAConflictAction`；后者为 `simplehda-disabled` 或 `external-load-blocked`。`SimpleHDAAudioEnabled` 表示恢复或直接驱动是否获准继续，不代表内置 ALC 一定执行。移除其他 AppleHDA 恢复方案或根补丁；修改标识的分支、未知驱动及其他驱动已经执行的补丁不在完整检测或撤销范围内。协作和互斥逻辑完成了构建及模拟验证，尚未进行真机共同注入启动验证。

## 启动参数

| 参数 | 用途 |
| :--- | :--- |
| `-shdaoff` | 停用全部后端 |
| `-shdavd` | 启用内置通用 HDA 后端；不需要指定 layout |
| `shdaid=X` | 原生模式选择 layout；优先于 `alcid=X` |
| `-shdahaloff` | 手动停用 HAL，供故障对照 |
| `shda-lang=en` | 指定名称语言，优先于自动探测 |
| `-shdadbg` | 开启 Debug 版本日志 |

无需添加 `keepsyms=1`。运行时链接所需的符号表由 OpenCore 的 `DisableLinkeditJettison` 保留，该 Quirk 必须成功生效。

原生模式优先级：**有效的 `shdaid` → 有效的 `alcid` → AppleALC 的设备属性选择规则**。支持 OpenCore DeviceProperties、SSDT `_DSM` 等注入的四字节小端 `layout-id`，也会规范化有效的整数属性。编号使用自己的 codec 和主板对应的值，`0` 不表示自动寻找有效 layout。非法参数会记录原因并尝试兼容来源。

通用模式可以不设置编号。可选的 `shdaid` / `alcid` / `layout-id` 用于匹配 codec 的 pin 和初始化、唤醒 verbs；指定编号本身不会改变通用后端选择，已启动的外置 ALC 协作模式例外。通用后端匹配标准 PCI HDA 控制器，并对上游表中明确支持的 0x0401 控制器作额外匹配；不涵盖 USB、蓝牙、SoundWire 或仅支持 DSP 协议的音频设备。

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

## HAL

HAL 仅用于原生后端，为 CoreAudio 提供 AppleHDA 专用属性与控制接口。驱动自动检测：**已安装就启用，未安装就使用普通 IOAudio 路径**。两种情况都无需设置开关。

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

产物位于 `Dist`，`DEBUG` 和 `RELEASE` 分别打包，每包均附 HAL 安装包及 SHA-256 校验清单。日常使用选择 `RELEASE`，排查问题选择 `DEBUG`。仅编译 Release：`zsh Tools/build.zsh Release`。

使用 Xcode 时，首次运行 `zsh Tools/prepare.zsh`，再打开 `SimpleHDA.xcodeproj`。按 `⌘B` 构建，构建阶段也会自动准备依赖和生成源码。

依赖固定在 `VendorVersions.json`，原版载荷位于 `Resources/AppleHDA.kext`。`SimpleHDAVoodoo.xcodeproj` 单独构建通用后端，构建脚本自动将其嵌入主驱动；不要另外向 OpenCore 添加内部后端。AppleALC 与 VoodooHDA 的适配代码和数据生成到 `Generated`，不会修改 Vendor 源码。版本号以 `Info.plist` 为准，标识为 `cn.laobamac.SimpleHDA`。

推送自动按 `Info.plist` 的版本更新 `v<版本>-alpha` 预发布，只保留最新预发布及附件。发布说明列出最近 5 条提交，文件名包含版本及提交短哈希。

发布正式 Release 后自动上传 `DEBUG`、`RELEASE` 包，例如 `SimpleHDA-Tahoe-v1.0.4-RELEASE.zip`；tag 使用与 `Info.plist` 一致的 `1.0.4` 或 `v1.0.4`。

## 验证与诊断

构建会校验两套后端、110 个 codec 配置、1406 个资源映射、663 组原生 pin 配置以及共用数据库生成的通用配置。内置 AppleHDA 600.2 使用固定的 Darwin 24 补丁配置，宿主驱动按实际内核版本筛选。每个发行包附有 `Verification.json`、载荷清单和补丁筛选记录。

本次双后端改动完成了构建与离线检查，尚未完成重启后的实机播放、录音、插孔切换与睡眠唤醒验收。`Verification.json` 中的 `hardware_audio_verified` 如实标为 `false`；版本边界不等于实机兼容性清单。

IORegistry 根节点提供 `SimpleHDABackend`、`SimpleHDAState` 和 `SimpleHDADetail`。控制器提供 layout 来源、codec 和配置应用状态。`stack-registered` 表示模块已注册，`audio-engine-published` 表示观察到音频引擎发布，两者均不能代替实际播放、录音验证。

## 致谢

[Lilu](https://github.com/acidanthera/Lilu) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [AppleALC](https://github.com/acidanthera/AppleALC) · [VoodooHDA](https://github.com/CloverHackyColor/VoodooHDA) · [Apple XNU](https://github.com/apple-oss-distributions/xnu)

第三方组件及许可见 [NOTICE](NOTICE.md)。

<div align="center">

Copyright © 2026 **laobamac**. All rights reserved.

</div>
