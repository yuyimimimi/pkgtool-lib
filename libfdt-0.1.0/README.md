# libfdt for Pkgtool

This package wraps libfdt 1.8.1 from the Device Tree Compiler (DTC) repository.
Only the `libfdt/` library sources are included; DTC tools and their GPL-only
sources are not part of this package.

- Upstream: https://git.kernel.org/pub/scm/utils/dtc/dtc.git
- Upstream revision: `81891f1efd3abd9b2eeba0d3ad6afc4424767351` (DTC repository commit)
- License: `(GPL-2.0-or-later OR BSD-2-Clause)` in upstream source headers.
  The BSD-2-Clause text is included in `LICENSES/BSD-2-Clause`.
- Pkgtool package ID/version: `libfdt@0.1.0` (adapter package version).
- Public service: `libfdt.api@1`, declared in `include/libfdt.h`.

The library is caller-owned and stateless: FDT functions consume caller-provided
blob pointers and do not allocate a singleton context. The K210 kernel's
`k210.device-tree` package uses it behind the existing `k210_dt_*` adapter;
Bootloader ownership and the a0 DTB handoff remain unchanged.
