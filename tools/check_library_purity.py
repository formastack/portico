#!/usr/bin/env python3
"""Check library boundaries, public headers and window surface ownership.

Run --self-test to exercise the same checks on synthetic source snippets.
Meson separately verifies the configured header installation plan.
"""

from __future__ import annotations

import posixpath
import re
import sys
from pathlib import Path

from c_source import is_library_test, strip_comments

ROOT = Path(__file__).resolve().parent.parent

STDOUT_RE = re.compile(
    r"(?<![A-Za-z0-9_])(?:printf|puts|putchar)\s*\("
    r"|fprintf\s*\(\s*stdout\b"
    r"|fputs\s*\([^,;]+,\s*stdout\b"
    r"|fwrite\s*\([^;]+,\s*stdout\b"
)

# Match identifier fragments such as optics_gfx_effect_liquid_glass.
MATERIAL_RE = re.compile(
    r"(?:optics|portico)_material"
    r"|prism_"
    r"|liquid_glass"
    r"|frosted_glass"
    r"|frosted_vibrancy"
    r"|acrylic"
    r"|\bmica\b"
    r"|mica_[a-z0-9_]"
    r"|_mica\b"
    r"|(?:OPTICS|PORTICO)_(?:UI|GFX)_[A-Z0-9_]*"
    r"(?:LIQUID_GLASS|FROSTED|ACRYLIC|MICA)[A-Z0-9_]*",
    re.IGNORECASE,
)
RETIRED_MOTION_RE = re.compile(r"optics_motion_|OPTICS_MOTION_")
LIBC_ALLOC_RE = re.compile(
    r"(?<![\w.>])(?:malloc|calloc|realloc|aligned_alloc|strdup|strndup|free)\s*\)*\s*\("
)

# Match whole identifiers, including address-taking and parenthesized calls.
# Comments and literals have already been stripped when these run.
RENDER_BEGIN_FRAME_RE = re.compile(r"\boptics_gfx_surface_begin_frame\b")
RENDER_BEGIN_FRAME_OWNER = Path("libs/render/src/frame/frame_mailbox.c")
SURFACE_WRITE_RE = re.compile(r"\bwl_surface_(?:attach|damage(?:_buffer)?)\b")
CURSOR_SURFACE_OWNER = Path("libs/window/src/wayland/cursor.c")
CURSOR_TARGET_RE = re.compile(r"\s*\(\s*target\s*->\s*cursor_surface\s*,")
CURSOR_MEMBER_RE = re.compile(r"(?:->|\.)\s*cursor_surface\b")
WINDOW_SURFACE_MEMBER_RE = re.compile(r"(?:->|\.)\s*surface\b")
SOURCE_SUFFIXES = {".c", ".h", ".m", ".mm"}

PUBLIC_SYMBOL_DECL_RE = re.compile(
    r"\b(?:OPTICS|PORTICO)_[A-Z]+_(?:API|INLINE)\b[^;{]*?\b(?:optics|portico)_[a-z]+_[a-z0-9_]+\s*\("
)
FORBIDDEN_LIB_DIRS = ("svg", "scene", "material", "motion", "gfx", "text")
SHADER_SUFFIXES = {".slang", ".glsl", ".comp", ".frag", ".vert"}
BOUNDARY_SUFFIXES = SOURCE_SUFFIXES | SHADER_SUFFIXES

INCLUDE_RE = re.compile(r'^[ \t]*(#)\s*(?:include|import)\s*[<"]([^>"]+)[>"]', re.MULTILINE)
GPU_HEADER_RE = re.compile(
    r"vulkan/.*|optics/gfx/vulkan\.h|d3d12\.h|d3dcommon\.h|dxgi(?:1_[0-9])?\.h|Metal/.*|webgpu/webgpu\.h"
)
# Public pkg-config requirements in dependency order. The header and shared
# library checks also account for transitive dependencies of these packages.
LIBRARY_REQUIREMENTS = {
    "window": set(),
    "audio": set(),
    "gamepad": set(),
    "render": {"window", "gfx"},
    "ui": {"gfx", "text"},
    "app": {"render", "ui"},
}
LIBRARY_DEPENDENCIES: dict[str, set[str]] = {}
for name, required in LIBRARY_REQUIREMENTS.items():
    dependencies = required.copy()
    for component in required - {"gfx", "text"}:
        dependencies.update(LIBRARY_DEPENDENCIES[component])
    LIBRARY_DEPENDENCIES[name] = dependencies
OPTICS_SYMBOL_RE = re.compile(r"\boptics_(?:gfx|text)_\w+", re.IGNORECASE)
MODULE_HEADER_RE = re.compile(r"(optics|portico)/([a-z]+)(?:\.h$|/)")
RETIRED_PREFIX_RE = re.compile(r"\boptics_(?:ui|window|app)(?:_|\b)", re.IGNORECASE)


def line_of(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def check_source(rel: Path, raw: str) -> list[str]:
    """Check a repository-relative source."""
    errors: list[str] = []
    umbrella = rel.parts[0] == "include"
    public = umbrella or (len(rel.parts) > 3 and rel.parts[2] == "include")
    if public and rel.suffix in SHADER_SUFFIXES:
        errors.append(f"{rel}: shader source must not live in public include/")

    code = strip_comments(raw)
    if public and rel.suffix == ".h" and PUBLIC_SYMBOL_DECL_RE.search(code):
        if 'extern "C"' not in strip_comments(raw, keep_strings=True):
            errors.append(f'{rel}: declares public symbols without an extern "C" guard')
    mod = "portico" if umbrella else rel.parts[1]

    def reject(pattern: re.Pattern[str], message: str) -> None:
        for match in pattern.finditer(code):
            errors.append(f"{rel}:{line_of(code, match.start())}: {message}")

    reject(RETIRED_PREFIX_RE, "use the Portico namespace for window, UI and app")
    reject(RETIRED_MOTION_RE, "use <portico/ui/motion.h> instead of the retired motion library")
    reject(MATERIAL_RE, f"{mod} references a branded OS material")
    # Tests follow their library's include boundaries. Only production
    # sources implement the shared library's I/O and presenter contracts.
    production = rel.suffix in SOURCE_SUFFIXES and not is_library_test(rel)
    if production:
        reject(STDOUT_RE, "shared library writes to stdout")
        if mod == "ui":
            reject(LIBC_ALLOC_RE, "route context storage through the device allocator")
        if mod == "render" and rel != RENDER_BEGIN_FRAME_OWNER:
            reject(RENDER_BEGIN_FRAME_RE, "frame_mailbox.c owns Optics frame damage")
    if mod in LIBRARY_DEPENDENCIES and not LIBRARY_DEPENDENCIES[mod]:
        reject(OPTICS_SYMBOL_RE, f"{mod} must be usable without Optics")
    if mod == "window" and production:
        if rel == CURSOR_SURFACE_OWNER:
            reject(WINDOW_SURFACE_MEMBER_RE, "keep the window surface out of cursor.c")
        else:
            reject(CURSOR_MEMBER_RE, "cursor.c owns the cursor surface")
        for match in SURFACE_WRITE_RE.finditer(code):
            if rel == CURSOR_SURFACE_OWNER and CURSOR_TARGET_RE.match(code, match.end()):
                continue
            errors.append(
                f"{rel}:{line_of(code, match.start())}: "
                "WSI owns swapchain buffers and damage"
            )

    # Shared private headers cannot assume any optional library is available.
    allowed = set(LIBRARY_DEPENDENCIES) | {"gfx", "text"} if umbrella else LIBRARY_DEPENDENCIES.get(mod, ())
    # Read quoted paths from raw text, but ignore directives inside comments.
    for match in INCLUDE_RE.finditer(raw):
        if code[match.start(1)] != "#":
            continue
        header = posixpath.normpath(match.group(2).replace("\\", "/"))
        # Resolve relative includes from the including file. A sibling's
        # private headers must not bypass the public dependency graph.
        target = Path(posixpath.normpath((rel.parent / header).as_posix()))
        if target.is_absolute() or target.parts[:1] == ("..",):
            errors.append(f"{rel}:{line_of(raw, match.start())}: "
                          f"use installed headers between projects: {header}")
            continue
        if len(target.parts) >= 4 and target.parts[0] == "libs" and target.parts[1] != mod:
            sibling = target.parts[1]
            if sibling in LIBRARY_DEPENDENCIES:
                if target.parts[2] != "include":
                    errors.append(f"{rel}:{line_of(raw, match.start())}: "
                                  f"private {sibling} header outside its library: {header}")
                    continue
                header = "/".join(target.parts[3:])
        module = MODULE_HEADER_RE.match(header)
        owner = module.group(2) if module else None
        if GPU_HEADER_RE.fullmatch(header):
            reason = "graphics-API header forbidden above gfx"
        elif header in {"portico/portico.h", "optics/optics.h"}:
            reason = "the umbrella header is for consumers"
        elif owner in LIBRARY_DEPENDENCIES and module.group(1) != "portico":
            reason = "use the Portico header namespace"
        elif owner in {"gfx", "text"} and module.group(1) != "optics":
            reason = "use the Optics header namespace"
        elif owner in FORBIDDEN_LIB_DIRS and owner not in {"gfx", "text"}:
            reason = "retired library header"
        elif module and owner != mod and owner not in allowed:
            reason = f"{mod} cannot depend on {owner}"
        else:
            continue
        errors.append(f"{rel}:{line_of(raw, match.start())}: {reason}: {header}")
    return errors


def check_tree() -> list[str]:
    errors: list[str] = []
    for root in (ROOT / "libs", ROOT / "include"):
        for path in sorted(root.rglob("*")):
            if path.suffix in BOUNDARY_SUFFIXES and path.is_file():
                raw = path.read_text(encoding="utf-8", errors="replace")
                errors += check_source(path.relative_to(ROOT), raw)

    for mod in LIBRARY_DEPENDENCIES:
        headers = ROOT / "libs" / mod / "include"
        if not (headers / "portico" / (mod + ".h")).is_file():
            errors.append(f"{headers.relative_to(ROOT)}: missing <portico/{mod}.h>")
        for header in headers.rglob("*.h"):
            if not header.is_relative_to(headers / "portico"):
                errors.append(f"{header.relative_to(ROOT)}: wrong public header namespace")
    for mod in FORBIDDEN_LIB_DIRS:
        if (ROOT / "libs" / mod).exists():
            errors.append(f"libs/{mod}: module does not belong in Portico")
    for owner in (CURSOR_SURFACE_OWNER, RENDER_BEGIN_FRAME_OWNER):
        if not (ROOT / owner).is_file():
            errors.append(f"{owner}: ownership check refers to a missing source")
    return errors


# Keep both positive and negative examples for material identifiers.
MUST_MATCH = (
    "#include <optics/material.h>",
    "optics_material_liquid_glass_filter_create",
    "optics_material_version",
    "prism_apply",
    "prism_liquid_glass_apply",
    "prism_acrylic_apply",
    "liquid_glass",
    "liquid_glass.comp.slang",
    "frosted_glass",
    "frosted_vibrancy",
    "mica.comp.slang",
    "optics_gfx_effect_liquid_glass",
    "optics_gfx_effect_frosted_glass",
    "portico_ui_style_liquid_glass_apply",
    "liquid_glass_apply",
    "acrylic_warmth",
    "mica_surface",
    "mica_blur",
    "PORTICO_UI_MATERIAL_MICA",
    "PORTICO_UI_MATERIAL_LIQUID_GLASS",
    "OPTICS_GFX_EFFECT_LIQUID_GLASS",
    "OPTICS_GFX_MICA_STRENGTH",
)

MUST_NOT_MATCH = (
    "optics_gfx_effect_blur",
    "optics_gfx_effect_shadow",
    "portico_ui_layout_opts",
    "critical_section",
    "medical_imaging",
    "metrics",
    "acropolis",
    "formica",
    "optics_gfx_bindless_register_storage_buffer",
)


def self_test() -> list[str]:
    errors: list[str] = []

    def expect_rejected(path: Path, source: str) -> None:
        if path.suffix not in BOUNDARY_SUFFIXES or not check_source(path, source):
            errors.append(f"{path}: accepted {source!r}")

    ui = Path("libs/ui/src/test.c")
    expect_rejected(ui, "return calloc(1, n);")
    errors += check_source(ui, "float free = width - used;")
    errors += check_source(Path("libs/ui/tests/allocator.c"), "free(buffer);")
    errors += check_source(Path("libs/ui/tests/bench/bench.c"), 'puts("report");')
    expect_rejected(Path("libs/ui/src/tests/helper.c"), 'puts("report");')
    expect_rejected(Path("libs/ui/tests/test.c"), "#include <optics/optics.h>")
    expect_rejected(Path("include/portico/portico.h"), "#include <optics/optics.h>")
    expect_rejected(Path("libs/app/include/portico/app.h"),
                    "PORTICO_APP_API void portico_app_test(void);")
    for text in MUST_MATCH:
        expect_rejected(ui, text)
    for text in MUST_NOT_MATCH:
        errors += check_source(ui, text)
    errors += check_source(ui, '/* liquid_glass */ const char *s = "liquid_glass";')

    # Shader code is scanned in libs/ and forbidden in both public trees.
    shader = Path("libs/ui/src/test.slang")
    errors += check_source(shader, "void main() {}")
    expect_rejected(shader, "void liquid_glass_apply() {}")
    for root in (Path("include"), Path("libs/ui/include")):
        expect_rejected(root / "portico/test.slang", "")
        header = root / "portico/test.h"
        declaration = "PORTICO_UI_API void portico_ui_test(void);"
        expect_rejected(header, '/* extern "C" */ ' + declaration)
        errors += check_source(header, 'extern "C" { ' + declaration + ' }')

    cursor = CURSOR_SURFACE_OWNER
    presenter = Path("libs/window/src/wayland/presenter.c")
    begin = "optics_gfx_surface_begin_frame(surface, nullptr, &frame);"
    errors += check_source(RENDER_BEGIN_FRAME_OWNER, begin)
    expect_rejected(presenter, begin)
    expect_rejected(Path("libs/render/src/render.c"), begin)
    expect_rejected(presenter, "r = optics_gfx_surface_begin_frame (s, &desc, &f);")
    errors += check_source(presenter, "portico_render_frame_begin(surface, &dmg, &frame);")
    errors += check_source(presenter, "my_optics_gfx_surface_begin_frame(s);")
    errors += check_source(presenter, "wl_surface_commit(pl->surface); wl_surface_damage_count = 0;")
    errors += check_source(presenter, '/* wl_surface_damage */ const char *s = "wl_surface_attach";')
    for name in ("wl_surface_attach", "wl_surface_damage", "wl_surface_damage_buffer"):
        allowed = f"{name} /* cursor */ (target -> cursor_surface, 0, 0, w, h);"
        errors += check_source(cursor, allowed)
        for file, code in (
            (presenter, allowed),
            (presenter, f"{name}(pl->surface, 0, 0, w, h);"),
            (cursor, f"{name}(pl->surface, 0, 0, w, h);"),
            (cursor, f"{name}(surface, 0, 0, w, h);"),
            (cursor, f"{name}(target->cursor_surface_other, 0, 0, w, h);"),
            (cursor, f"auto indirect = &{name};"),
            (cursor, f"({name})(pl->surface, 0, 0, w, h);"),
        ):
            expect_rejected(file, code)
    expect_rejected(presenter, "pl->mouse.cursor_surface = pl->surface;")
    expect_rejected(cursor, "target->cursor_surface = pl->surface;")

    for mod, directive in (
        ("app", "#include <optics/window.h>"),
        ("window", "#include <portico/gfx.h>"),
        ("ui", '#include "../../../../optics/libs/text/src/platform.h"'),
        ("ui", "void optics_ui_old_name(void);"),
        ("window", "#include <optics/text.h>"),
        ("window", "#include <optics/gfx.h>"),
        ("window", "#include <portico/render.h>"),
        ("audio", "#include <portico/window/event.h>"),
        ("audio", "optics_gfx_device *device;"),
        ("gamepad", "#include <optics/gfx/core.h>"),
        ("gamepad", "#include <portico/audio.h>"),
        ("render", "#include <portico/ui.h>"),
        ("render", "#include <optics/text.h>"),
        ("ui", "#include <portico/app.h>"),
        ("app", "#include <vulkan/vulkan_wayland.h>"),
        ("ui", "#include <optics/gfx/vulkan.h>"),
        ("ui", '#include "d3d12.h"'),
        ("ui", '#include <dxgi1_6.h>'),
        ("ui", '#include <webgpu/webgpu.h>'),
        ("window", "#import <Metal/Metal.h>"),
        ("window", '#include "portico/ui.h"'),
        ("ui", "#include <portico/window/host.h>"),
        ("ui", '#include "../../window/include/portico/window/host.h"'),
        ("window", '#include "../../ui/src/internal.h"'),
        ("ui", "#include <optics/gfx/../window/host.h>"),
        ("ui", '#include "optics/material/surface.h"'),
        ("window", 'puts("debug");'),
        ("window", "int optics_motion_frame;"),
        ("app", "int portico_app_mica;"),
    ):
        path = Path("libs") / mod / "src" / "test.m"
        expect_rejected(path, directive)
        errors += check_source(path, f"/*\n{directive}\n*/")
    for mod, directive in (
        ("render", "#include <optics/gfx/core.h>"),
        ("render", "#include <portico/window/presentation.h>"),
        ("window", "#include <portico/window.h>"),
        ("audio", "#include <portico/audio.h>"),
        ("gamepad", "#include <portico/gamepad.h>"),
        ("ui", "#include <optics/text.h>"),
        ("ui", '#include "src/text/seam.h"'),
        ("app", "#include <optics/gfx/core.h>"),
        ("ui", "#include <portico/ui/motion.h>"),
        ("app", '#include "portico/window.h"\n#include <portico/ui.h>'),
    ):
        errors += check_source(Path("libs") / mod / "test.h", directive)

    return errors


def main() -> int:
    testing = "--self-test" in sys.argv[1:]
    label = "library purity self-test" if testing else "library purity"
    errors = self_test() if testing else check_tree()
    if errors:
        print(f"{label} failed:", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1
    print(f"{label} ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
