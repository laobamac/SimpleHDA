<!--
  README.en.md
  SimpleHDA

  Created by laobamac on 2026/8/18.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

HDA audio for macOS Tahoe and later

![Version](https://img.shields.io/badge/version-1.0.4-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)

[简体中文](README.md) · **English** · [Download](https://github.com/laobamac/SimpleHDA/releases)

</div>

Includes AppleALC configurations and a generic VoodooHDA backend. Configure only **Lilu → SimpleHDA**. Supports Intel / AMD x86_64, automatic HAL detection and device names in 41 languages.

| Mode | Setup |
| :--- | :--- |
| Native | Restore AppleHDA with a layout suited to your hardware |
| Generic | Add `-shdavd`; no layout required |

## Installation

1. Extract the `RELEASE` package and copy `SimpleHDA.kext` to `EFI/OC/Kexts`.
2. Enable **Lilu → SimpleHDA** in OpenCore `Kernel → Add`. Requires Lilu ≥ 1.7.1.
3. Set `Kernel → Quirks → DisableLinkeditJettison = true`. `keepsyms=1` is unnecessary.
4. Keep a working layout for native mode, or add `-shdavd` for generic mode, then reboot.

Each package includes an OpenCore entry example, optional HAL installer, licenses and SHA-256 manifest. HAL is used only in native mode and is detected automatically; without it, the ordinary IOAudio path is used. To uninstall: `sudo zsh Tools/uninstall_hal.zsh`, then reboot.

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

Device names follow NVRAM `prev-lang:kbd`, with Simplified Chinese as the fallback. Override with `shda-lang=en`, `ja`, `zh_CN`, `zh_TW`, or another supported language.

## Driver compatibility

When external AppleALC is enabled in the same boot, SimpleHDA continues restoring AppleHDA while external AppleALC supplies the patches; embedded ALC callbacks are skipped. Native cooperation takes priority over `-shdavd` in this case. External AppleALC disabled with `-alcoff` does not participate.

Do not combine with external VoodooHDA, other AppleHDA restoration solutions or root patches. The generic backend supports compatible PCI HDA controllers; USB, Bluetooth, SoundWire and DSP-only devices are outside its scope.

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

Third-party licenses: [NOTICE](NOTICE.md). Copyright © 2026 laobamac.
