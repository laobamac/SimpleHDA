<!--
  NOTICE.md
  SimpleHDA

  Created by laobamac on 2026/8/20.
  Copyright © 2026 laobamac. All rights reserved.
-->
# Third-party components

Copyright © 2026 laobamac. All rights reserved. Third-party components retain their own licenses.

- Apple's XNU kxld sources retain their Apple Public Source License headers. The build adapts these sources for the kernel SDK; packages include `xnu-APPLE_LICENSE`.
- Lilu's plugin bootstrap retains its original BSD license and copyright. Packages include `Lilu-LICENSE.txt`.
- MacKernelSDK and the SDK headers retain their original licenses and copyright.
- `Resources/AppleHDA.kext` contains original AppleHDA 600.2 binaries, resources, translations and the signed legacy HAL plug-in from macOS 15.8 KDK 24H23. These remain Apple's proprietary components, subject to Apple's applicable terms.

The x86_64 `OSvKernDSPLib` and `vecLib` binaries in `Resources/GoldenGate` were recovered from the macOS Tahoe 26.7.3 kernel collection. They remain Apple proprietary components. `Resources/GoldenGate.json` records their source UUIDs and file hashes.

Dependency revisions are pinned in `VendorVersions.json`. Original AppleHDA file hashes are recorded in `Resources/AppleHDA.json`; the build verifies them before generating the embedded payload.

The native backend incorporates the AppleALC core and codec resources under its BSD license. Generated adaptations retain the upstream copyright; packages include `AppleALC-LICENSE.txt`. Pin configuration data is shared with the generic backend.

The generic backend is built from CloverHackyColor/VoodooHDA, using the system IOAudioFamily. Original VoodooHDA, FreeBSD hdac and Apple sample-code notices are retained. Packages include `VoodooHDA-LICENSE` and `VoodooHDA-ThirdParty-License.h`. The preference pane and settings loader are not distributed.
