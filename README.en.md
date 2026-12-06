<!--
  README.en.md
  SimpleHDA

  Created by laobamac on 2026/8/18.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

**HDA audio for macOS Tahoe and later**

![Version](https://img.shields.io/badge/version-1.0.4-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)
![OpenCore](https://img.shields.io/badge/boot-OpenCore-16a34a)

[简体中文](README.md) · **English**

OpenCore injection · Native layouts / Generic HDA · Automatic HAL detection · Localized device names

</div>

---

Includes AppleALC configurations and a generic VoodooHDA backend. Configure only **Lilu → SimpleHDA**. Supports Intel / AMD x86_64, automatic HAL detection and device names in 41 languages.

| Mode | Setup |
| :--- | :--- |
| Native | Restore AppleHDA with a layout suited to your hardware |
| Generic | Add `-shdavd`; no layout required |

## Requirements

| Component | Requirement |
| :--- | :--- |
| System | macOS Tahoe and later; current kernel bounds: Darwin 25–27 |
| Architecture | Intel / AMD x86_64 |
| Bootloader | OpenCore with `DisableLinkeditJettison` enabled |
| Dependency | Lilu ≥ 1.7.1 |

## Installation

1. Extract the `RELEASE` package and copy `SimpleHDA.kext` to `EFI/OC/Kexts`.
2. Enable **Lilu → SimpleHDA** in OpenCore `Kernel → Add`. Requires Lilu ≥ 1.7.1.
3. Set `Kernel → Quirks → DisableLinkeditJettison = true`. `keepsyms=1` is unnecessary.
4. Keep a working layout for native mode, or add `-shdavd` for generic mode, then reboot.

Each package includes an OpenCore entry example, optional HAL installer, licenses and SHA-256 manifest.

## Boot arguments

| Argument | Purpose |
| :--- | :--- |
| `shdaid=X` | Select a layout, taking priority over `alcid=X` |
| `-shdavd` | Enable the embedded generic HDA backend |
| `-shdaoff` | Disable SimpleHDA |
| `-shdahaloff` | Disable HAL |
| `shda-lang=en` | Override the device name language |
| `-shdadbg` | Enable logging in Debug builds |

Layout priority: **valid `shdaid` → valid `alcid` → device properties**. Supports `layout-id` injected through DeviceProperties or SSDT. `0` does not select a layout automatically. Generic mode can optionally use a layout's pin and initialization data.

<details>
<summary>Languages supported by shda-lang (41 locales)</summary>

The language is detected from NVRAM `prev-lang:kbd` by default. Priority: **valid `shda-lang` → NVRAM language → `zh_CN`**. For example, `shda-lang=ja` forces Japanese. Reboot after changing it.

OpenCore may fix `prev-lang:kbd` to a value that differs from the logged-in user's language. Use `shda-lang` to override it when needed.

| Value | Language |
| :--- | :--- |
| `ar` | Arabic |
| `ca` | Catalan |
| `cs` | Czech |
| `da` | Danish |
| `de` | German |
| `el` | Greek |
| `en` | English |
| `en_AU` | English (Australia) |
| `en_GB` | English (United Kingdom) |
| `es` | Spanish |
| `es_419` | Spanish (Latin America) |
| `es_US` | Spanish (United States) |
| `fi` | Finnish |
| `fr` | French |
| `fr_CA` | French (Canada) |
| `he` | Hebrew |
| `hi` | Hindi |
| `hr` | Croatian |
| `hu` | Hungarian |
| `id` | Indonesian |
| `it` | Italian |
| `ja` | Japanese |
| `ko` | Korean |
| `ms` | Malay |
| `nl` | Dutch |
| `no` | Norwegian |
| `pl` | Polish |
| `pt_BR` | Portuguese (Brazil) |
| `pt_PT` | Portuguese (Portugal) |
| `ro` | Romanian |
| `ru` | Russian |
| `sk` | Slovak |
| `sl` | Slovenian |
| `sv` | Swedish |
| `th` | Thai |
| `tr` | Turkish |
| `uk` | Ukrainian |
| `vi` | Vietnamese |
| `zh_CN` | Simplified Chinese (fallback) |
| `zh_HK` | Traditional Chinese (Hong Kong) |
| `zh_TW` | Traditional Chinese (Taiwan) |

Values are case-insensitive, and `-` and `_` are interchangeable, such as `zh-CN` and `zh_CN`.

Chinese aliases: `zh-Hans` and `zh-Hans-CN` → `zh_CN`; `zh-Hant` and `zh-Hant-TW` → `zh_TW`; `zh-Hant-HK` → `zh_HK`.

If a regional value is unavailable, the base language is tried, such as `en_US` → `en` or `ja_JP` → `ja`. Invalid boot arguments do not override automatic detection.

</details>

## Driver compatibility

When external AppleALC is enabled in the same boot, SimpleHDA continues restoring AppleHDA while external AppleALC supplies the patches; embedded ALC callbacks are skipped. Native cooperation takes priority over `-shdavd` in this case. External AppleALC disabled with `-alcoff` does not participate.

Do not combine with external VoodooHDA, other AppleHDA restoration solutions or root patches. The generic backend supports compatible PCI HDA controllers; USB, Bluetooth, SoundWire and DSP-only devices are outside its scope.

## HAL

HAL is used only in native mode and provides AppleHDA-specific properties and controls to CoreAudio. SimpleHDA detects it automatically: **installed HAL is enabled; without HAL, the ordinary IOAudio path is used**. Neither configuration requires a switch.

The installer places the original signed plug-in at:

```text
/Library/Audio/Plug-Ins/SimpleHDA/AppleHDAHALPlugIn.bundle
```

Reboot after installation or removal. Mounting the EFI partition is unnecessary. To uninstall:

```zsh
sudo zsh Tools/uninstall_hal.zsh
```

## Building

Requires full Xcode, Git and Python 3.

```zsh
zsh Tools/build.zsh
python3 Tools/package.py
```

Packages are written to `Dist`. For Xcode, run `zsh Tools/prepare.zsh` first, then open `SimpleHDA.xcodeproj`. Pushes update the current version's `alpha` prerelease; formal release tags must match `Info.plist`.

Builds and offline checks are complete. Hardware playback, capture, jack switching and sleep/wake remain unverified. Each package's `Verification.json` records verification scope; IORegistry exposes `SimpleHDAState` and `SimpleHDAALCProvider` for diagnostics.

## Credits

[Lilu](https://github.com/acidanthera/Lilu) · [AppleALC](https://github.com/acidanthera/AppleALC) · [VoodooHDA](https://github.com/CloverHackyColor/VoodooHDA) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [XNU](https://github.com/apple-oss-distributions/xnu)

See [NOTICE](NOTICE.md) for third-party components and licenses.

<div align="center">

Copyright © 2026 **laobamac**. All rights reserved.

</div>
