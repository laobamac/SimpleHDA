<!--
  README.en.md
  SimpleHDA

  Created by laobamac on 2026/8/18.
  Copyright © 2026 laobamac. All rights reserved.
-->
<div align="center">

# SimpleHDA

**Dual-backend HDA audio for macOS Tahoe and later**

![Version](https://img.shields.io/badge/version-1.0.3-2563eb)
![macOS](https://img.shields.io/badge/macOS-26%20%7C%2027-111827)
![Architecture](https://img.shields.io/badge/arch-x86__64-6b7280)
![OpenCore](https://img.shields.io/badge/boot-OpenCore-16a34a)

[简体中文](README.md) · **English**

OpenCore injection · Native layouts / Generic HDA driver · Automatic HAL detection · Localized names

</div>

---

SimpleHDA restores AppleHDA and includes the AppleALC core and codec resources. Select a layout with `shdaid=X`, the compatible `alcid=X`, or device properties. Add `-shdavd` to select the embedded VoodooHDA backend. Configure only **Lilu → SimpleHDA** in OpenCore; separate AppleALC and VoodooHDA kexts are unnecessary.

The native backend prefers the system copies of `OSvKernDSPLib` and `vecLib` and uses embedded copies when absent. The generic backend drives HDA controllers through the system IOAudioFamily and does not load AppleHDA/DSP payloads or require the Apple-specific HAL.

## Requirements

| Component | Requirement |
| :--- | :--- |
| System | macOS Tahoe 26 onward; current kernel bounds are Darwin 25–27 |
| Architecture | Intel / AMD x86_64 |
| Bootloader | OpenCore with `Kernel → Quirks → DisableLinkeditJettison` enabled |
| Dependencies | Lilu ≥ 1.7.1 |
| Configuration | Native: valid `shdaid` / `alcid` / `layout-id`; generic: `-shdavd` |

## Installation

1. Download the `RELEASE` package from [Releases](https://github.com/laobamac/SimpleHDA/releases), extract it and copy `SimpleHDA.kext` to `EFI/OC/Kexts`.
2. Add it to `Kernel → Add` in this order: **Lilu → SimpleHDA**. The package includes an example entry in `OpenCore-Kernel-Add.plist`.
3. Ensure `Kernel → Quirks → DisableLinkeditJettison` is `true` and retain the working layout and ACPI configuration for native mode, or add `-shdavd` for generic mode.
4. Optionally install `SimpleHDA-HAL-1.0.3.pkg`.
5. Reboot.

When external AppleALC is enabled alongside SimpleHDA, SimpleHDA continues restoring AppleHDA, DSP dependencies and resource services. External AppleALC supplies the controller, codec, layout and pin patches; all embedded ALC property, patch and entitlement callbacks are skipped. Selection requires the external module to be loaded and started and no `-alcoff` argument. It occurs before Lilu dispatches driver patches and supports either configuration order. External AppleALC must support the running system and selected codec/layout. AppleALCU uses the same cooperation path and retains its digital-only scope.

If `-shdavd` is also set, native cooperation takes priority to avoid mixing a started external ALC with the generic backend. A valid `shdaid` / `alcid` override is written to the analog controller's `alc-layout-id` before the restored stack is registered. An unloaded AppleALC or one disabled with `-alcoff` does not replace the embedded backend. IORegistry exposes `SimpleHDAALCProvider` as `embedded`, `not-applicable` or the external module identifier; `SimpleHDABackendRequested` and `SimpleHDABackend` record the requested and effective backends.

External VoodooHDA remains a competing hardware driver: detection at startup, System KC readiness or the final registration check disables SimpleHDA audio initialization. The load guard rejects other AppleALC/AppleALCU modules arriving after provider selection and external VoodooHDA arriving after stack ownership is committed. Patch providers are not switched while running. Checks and registration share the kernel kext lock; protection survives partial registration failure. The generic backend checks open controller ownership and attached AppleHDA, AppleGFXHDA and VoodooHDA clients during probe and before hardware initialization.

The IORegistry root retains `SimpleHDAConflictDriver` and `SimpleHDAConflictAction`, with actions `simplehda-disabled` or `external-load-blocked`. `SimpleHDAAudioEnabled` permits restoration or direct driving and does not imply that embedded ALC callbacks run. Remove other AppleHDA restoration solutions or root patches. Renamed forks, unknown drivers and patches already applied by another driver are outside complete detection or rollback coverage. Cooperation and exclusion have passed builds and simulated checks; simultaneous injection has not been tested on hardware.

## Boot arguments

| Argument | Purpose |
| :--- | :--- |
| `-shdaoff` | Disable all backends |
| `-shdavd` | Enable the embedded generic HDA backend; no layout required |
| `shdaid=X` | Select a native layout, taking priority over `alcid=X` |
| `-shdahaloff` | Manually disable HAL for troubleshooting |
| `shda-lang=en` | Override the automatically detected language of device names |
| `-shdadbg` | Enable logging in the Debug build |

The `keepsyms=1` boot argument is not required. OpenCore's `DisableLinkeditJettison` preserves the symbol tables needed for runtime linking, so this quirk must take effect successfully.

Native precedence: **valid `shdaid` → valid `alcid` → AppleALC device-property rules**. Four-byte little-endian `layout-id` injected through DeviceProperties or SSDT is supported; valid integer properties are normalized. Select a value appropriate for your codec and board. `0` does not automatically discover a working layout. Invalid arguments are logged and compatible sources are tried.

Generic mode requires no layout. An optional `shdaid` / `alcid` / `layout-id` selects codec pin and boot/wake verb data; supplying a layout does not change the generic backend choice, except when a started external ALC selects native cooperation. Standard PCI HDA controllers are matched, along with known 0x0401 controllers explicitly listed upstream. USB, Bluetooth, SoundWire and DSP-only audio protocols are outside this backend.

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

## HAL

HAL is used only by the native backend and provides AppleHDA-specific properties and controls to CoreAudio. SimpleHDA detects it automatically: **installed HAL is enabled; without HAL, the ordinary IOAudio path is used**. Neither configuration requires a switch.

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

Separate `DEBUG` and `RELEASE` packages are written to `Dist`. Each includes the HAL installer and SHA-256 manifest. Use `RELEASE` for daily use and `DEBUG` for troubleshooting. To build only Release, run `zsh Tools/build.zsh Release`.

For Xcode, run `zsh Tools/prepare.zsh` once before opening `SimpleHDA.xcodeproj`. Press `⌘B` to build. The build phase also prepares dependencies and generated sources automatically.

Dependencies are pinned in `VendorVersions.json`; the original payload is in `Resources/AppleHDA.kext`. `SimpleHDAVoodoo.xcodeproj` builds the generic backend separately and the build embeds it in the main kext. Do not add the internal backend to OpenCore. Adapted sources and data are generated under `Generated`, leaving Vendor checkouts unchanged. `Info.plist` supplies the version, and the bundle identifier is `cn.laobamac.SimpleHDA`.

Each push updates the `v<version>-alpha` prerelease using the version in `Info.plist`, keeping only the latest prerelease and assets. Release notes list the five most recent commits. Filenames include the version and short commit hash.

Publishing a formal Release automatically uploads `DEBUG` and `RELEASE` packages, such as `SimpleHDA-Tahoe-v1.0.3-RELEASE.zip`. Use `1.0.3` or `v1.0.3` as the tag, matching `Info.plist`.

## Verification and diagnostics

The build validates both backends, 110 codec profiles, 1406 resource mappings, 663 native pin configurations and the generic tables generated from the same pin database. AppleHDA 600.2 uses a fixed Darwin 24 patch profile; host-driver patches use the running kernel version. Packages include `Verification.json`, payload manifests and patch-selection records.

These changes have build and offline validation, but playback, recording, jack switching and sleep/wake have not been validated after a hardware reboot. `hardware_audio_verified` is explicitly `false` in the report. Kernel bounds are not a hardware compatibility certification.

IORegistry exposes `SimpleHDABackend`, `SimpleHDAState` and `SimpleHDADetail` at the root, with layout, codec and resource status on controllers. `stack-registered` means registration completed; `audio-engine-published` means an audio engine was observed. Neither proves audible output or successful capture.

## Acknowledgments

[Lilu](https://github.com/acidanthera/Lilu) · [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) · [AppleALC](https://github.com/acidanthera/AppleALC) · [VoodooHDA](https://github.com/CloverHackyColor/VoodooHDA) · [Apple XNU](https://github.com/apple-oss-distributions/xnu)

See [NOTICE](NOTICE.md) for third-party components and licenses.

<div align="center">

Copyright © 2026 **laobamac**. All rights reserved.

</div>
