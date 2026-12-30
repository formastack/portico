# Agent Directives

## 1. Operational Guardrails (Hard Constraints)
- **Prohibited Git Commands**: NEVER execute `git stash`, `git branch`, or `git reset`.
- **Command Termination**: All commands MUST be finite and self-terminating. Never start background servers or unbounded loops without a strict timeout.
- **Clean Git State**: Do not leave scratch files, temporary binaries, or untracked test logs in the working tree.
- **macOS CI** stays disabled by default. Obtain explicit permission from the repository owner before restoring, enabling, dispatching or retrying any macOS CI job. A general request to push or run CI does not grant this permission.

## 2. Core Mental Model & Subsystem Boundaries
- **Topology**: Portico is a cross-platform framework for native applications. Native services and the root Cargo workspace build independently. Only the optional graphics stack uses Optics (ADR-0001, ADR-0002).
  - `window`: Native window, events, input, lifecycle, display pacing and presentation coordination. Wayland only on Linux, Win32 on Windows, NativeActivity on Android. Preserve the existing Cocoa host.
  - `audio` and `gamepad`: Independent native services. Neither requires a window, a UI or a renderer.
  - `portico-platform` and `portico-android`: Rust application directories and Android startup. Applications own data formats, migrations and lifecycle policy.
  - `render` (→ window, gfx): Optics adapter, immutable packets, canvas replay, surface management and readback.
  - `ui` (`libportico_ui`, → gfx, text): Immediate-mode UI engine, layout (Grid/Flex/Flow), retained store, per-context format-agnostic vector icon registry, header-only closed-form motion vocabulary (`<portico/ui/motion.h>`), accessibility tree. Headless: must never include a windowing header.
  - `app` (`libportico_app`, → render, ui): Application shell. Connects `ui` to the window loop through `render` and implements `portico_render_host` over a `portico_ui` context.
- **Pure C23 Baseline**: Idiomatic modern C (`-std=c23`) across all modules:
  - Pointers: Always use `nullptr` (never `NULL` or `0`).
  - Zero-initialization: Always use `{}` (never `{0}`).
  - Enums: Explicit underlying types (`typedef enum name : uint32_t { ... }`).
  - Attributes: Standard C23 `[[nodiscard]]`, `[[reproducible]]`, `[[unsequenced]]`.
  - Assertions: Standard C23 `static_assert(cond, msg)`.
- **Descriptor Rule (ADR-0166)**: Public functions take at most four parameters and group extra configuration into a single typed descriptor (`const portico_<mod>_<item>_opts *` or `_desc *`). Scalar setters and getters stay positional. Pure math and geometry kernels keep positional operands and are exempt from the parameter limit. Express variants through descriptor fields. Do not use variant suffixes (`_ex`, `_wrapped`, `_primary`).
- **Semantic Naming & Namespace (ADR-0001)**: Every library uses its canonical semantic name under `libs/<mod>/`, installs headers under `include/portico/`, prefixes public C symbols with `portico_<mod>_`, and publishes `portico-<mod>` crates.
- **Core Purity Boundary (ADR-0174)**: Core libraries must NEVER embed external asset/document format parsers (SVG, PNG, JPEG, glTF, JSON) or branded OS materials (`optics_material_`, `liquid_glass`, `mica`, `acrylic`). Review dependencies and embedded parsers. `tools/check_library_purity.py` checks branded identifiers, retired directories and header boundaries.
- **Zero-Alloc Steady-State Frame**: A frame that builds the same widgets as the previous one runs `portico_ui_begin` ➔ `portico_ui_end` without calling libc `malloc`/`calloc`/`realloc`/`free`, whatever the input; it borrows from the per-frame arena (`ui->arena`). Structural change (a node entering or leaving, the node store resizing) may use the persistent allocator. Enforced by `libs/ui/tests/test_zero_alloc.c`.
- **Library Stdout Purity**: Shared library TUs must never write to `stdout` (`printf`, `puts`), reserving stdout for IPC. Use `stderr` for diagnostics.

## 3. Engineering Discipline
- **Mechanisms Over Exhortations**: Rely on C23 compiler attributes (`[[nodiscard]]`, `static_assert`), link-time library separation, and automated tests to guarantee invariants. Never rely on natural-language comments alone.
- **Anti-Inflation**: Do not mint pseudo-invariant tags. Model states via typed enums, and layout metrics via design constants ([enforced invariants](docs/dev/standards/architecture.md#enforced-invariants)).
- **Verification**: Run `meson test -C build` and the [CI formatting check](docs/dev/guides/setup.md#formatting) before declaring tasks complete. Check new untracked sources explicitly.
- **Clean Epistemic Lineage**: New references must resolve to [Portico decisions](docs/adr/index.md). Inherited Optics numbers refer to the linked source register.

## 4. Project rules and procedures

Start with [project governance](docs/governance.md#responsibilities).
Follow the relevant decisions, standards and procedures before changing
a contract or documentation.
