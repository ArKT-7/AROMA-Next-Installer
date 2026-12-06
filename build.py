#!/usr/bin/env python3
"""
Cross-compiler build & packaging script for AROMA-Next-Installer.
Supports Zig (`zig cc`) to produce static Linux/Android recovery binaries
for arm64-v8a (aarch64), armeabi-v7a (arm), and x86_64, plus flashable ZIPs.
"""

import argparse
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ANI_REGISTERED_FUNCS = {
    "setcolor", "ini_set", "ini_get", "calibrate", "calibrate_matrix", "calibtool",
    "theme", "accent", "is_volkey", "fontload", "fontresload", "loadlang", "lang",
    "getvar", "setvar", "appendvar", "prependvar", "file_getprop", "prop", "zipprop",
    "resprop", "sysprop", "property_get", "writetmpfile", "write", "readtmpfile", "read",
    "ziptotmp", "restotmp", "readfile", "readfile_aroma", "zipread", "resread",
    "zipexec", "resexec", "run_program", "exec", "anisplash", "splash", "checkbox",
    "form", "selectbox", "textbox", "viewbox", "checkviewbox", "agreebox", "menubox",
    "slider", "inputbox", "summary", "preset_save", "preset_load", "sound",
    "net_status", "require_network", "handover_to_recovery", "live_appearance", "install", "filemanager",
    "alert", "textdialog", "confirm", "getdisksize", "getdiskfree", "getdiskusedpercent",
    "cmp", "cal", "iif", "exit", "pleasewait", "reboot", "back", "goto", "gotolabel",
    "include", "eval", "wizard",
}

ANI_BUILTIN_ICONS = {
    "@welcome", "@install", "@installbutton", "@customize", "@personalize", "@apps",
    "@info", "@alert", "@confirm", "@update", "@license", "@agreement", "@default",
    "@next", "@back", "@finish", "@menu",
}


def lint_aroma_config(cfg_path: Path) -> list[str]:
    """Static Edify linter for aroma-config / *.edify files. Returns list of error strings."""
    errors: list[str] = []
    warnings: list[str] = []
    raw = cfg_path.read_bytes()
    if len(raw) >= 65536:
        errors.append(f"{cfg_path}: exceeds 65536-byte MAX_FILE_GETPROP_SIZE ({len(raw)} bytes)")
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        return [f"{cfg_path}: invalid UTF-8 ({exc})"]

    if "\r" in text:
        warnings.append(f"{cfg_path}: contains CR (CRLF) line endings; use LF")

    # Strip comments and tokenize strings/parens/identifiers
    i, n = 0, len(text)
    in_str, depth = False, 0
    cur_str: list[str] = []
    strings: list[str] = []
    code_chars: list[str] = []
    while i < n:
        ch = text[i]
        if in_str:
            if ch == "\\" and i + 1 < n:
                cur_str.append(text[i + 1])
                i += 2
                continue
            if ch == '"':
                in_str = False
                strings.append("".join(cur_str))
                cur_str = []
                code_chars.append('""')
                i += 1
                continue
            cur_str.append(ch)
            i += 1
            continue
        if ch == "#":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == '"':
            in_str = True
            cur_str = []
            i += 1
            continue
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth < 0:
                errors.append(f"{cfg_path}: unmatched ')'")
                depth = 0
        code_chars.append(ch)
        i += 1

    if in_str:
        errors.append(f"{cfg_path}: unterminated string literal")
    if depth != 0:
        errors.append(f"{cfg_path}: unbalanced parentheses (depth={depth})")

    stripped = "".join(code_chars)
    ifs = len(re.findall(r"\bif\b", stripped))
    endifs = len(re.findall(r"\bendif\b", stripped))
    if ifs != endifs:
        errors.append(f"{cfg_path}: unbalanced if/endif (if={ifs}, endif={endifs})")

    funcs = set(re.findall(r"\b([a-zA-Z_][a-zA-Z0-9_]*)\s*\(", stripped)) - {"if"}
    unknown = sorted(funcs - ANI_REGISTERED_FUNCS)
    if unknown:
        errors.append(f"{cfg_path}: unregistered Edify function(s): {', '.join(unknown)}")

    # Check @icon references (exact single-token strings starting with @)
    for s in strings:
        if s.startswith("@") and len(s) > 1 and " " not in s and not s.startswith("@center"):
            if s not in ANI_BUILTIN_ICONS:
                warnings.append(f"{cfg_path}: non-builtin icon '{s}' (ensure custom PNG exists in aroma/icons/)")

    for w in warnings:
        print(f"[lint WARN] {w}")
    if not errors:
        print(f"[lint OK]   {cfg_path} ({len(funcs)} funcs, {ifs} if/endif, {len(raw)} bytes)")
    return errors


ANI_WIZARD_PAGE_TYPES = {
    "welcome", "viewbox", "textbox", "agreebox", "selectbox", "radio",
    "checkbox", "menubox", "slider", "input", "inputbox", "summary",
    "install", "alert", "confirm", "filemanager", "reboot",
}


def _strip_jsonc(text: str) -> str:
    """Strip // and /* */ comments and trailing commas from JSONC text."""
    out: list[str] = []
    i, n, in_str = 0, len(text), False
    while i < n:
        ch = text[i]
        if in_str:
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if ch == '"':
                in_str = False
            i += 1
            continue
        if ch == '"':
            in_str = True
            out.append(ch)
            i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                i += 1
            i += 2
            continue
        out.append(ch)
        i += 1
    cleaned = "".join(out)
    return re.sub(r",(\s*[}\]])", r"\1", cleaned)


def lint_wizard_json(json_path: Path) -> list[str]:
    """Static validator for declarative ani-wizard.json / JSONC files."""
    errors: list[str] = []
    try:
        raw = json_path.read_text(encoding="utf-8-sig")
    except Exception as exc:
        return [f"{json_path}: cannot read UTF-8 ({exc})"]
    try:
        doc = json.loads(_strip_jsonc(raw))
    except json.JSONDecodeError as exc:
        return [f"{json_path}: JSON syntax error: {exc}"]

    if not isinstance(doc, dict):
        return [f"{json_path}: root must be a JSON object"]
    pages = doc.get("pages")
    if not isinstance(pages, list) or not pages:
        return [f"{json_path}: missing non-empty 'pages' array"]

    page_ids = {p.get("id") for p in pages if isinstance(p, dict) and isinstance(p.get("id"), str)}
    for idx, p in enumerate(pages):
        if not isinstance(p, dict):
            errors.append(f"{json_path}: pages[{idx}] must be an object")
            continue
        ptype = p.get("type", "viewbox")
        if ptype not in ANI_WIZARD_PAGE_TYPES:
            errors.append(f"{json_path}: pages[{idx}] unknown type '{ptype}'")
        nxt = p.get("next")
        if isinstance(nxt, str) and nxt and nxt not in page_ids:
            errors.append(f"{json_path}: pages[{idx}].next '{nxt}' does not match any page id")
        for it in p.get("items", []) if isinstance(p.get("items"), list) else []:
            if isinstance(it, dict):
                jt = it.get("jump_to")
                if isinstance(jt, str) and jt and jt not in page_ids:
                    errors.append(f"{json_path}: pages[{idx}] item jump_to '{jt}' not found in page ids")

    if not errors:
        print(f"[lint OK]   {json_path} ({len(pages)} pages, {len(raw.encode('utf-8'))} bytes)")
    return errors

ROOT = Path(__file__).resolve().parent

CORE_SRCS = [
    # zlib 1.4
    "libs/zlib/adler32.c",
    "libs/zlib/compress.c",
    "libs/zlib/crc32.c",
    "libs/zlib/deflate.c",
    "libs/zlib/infback.c",
    "libs/zlib/inffast.c",
    "libs/zlib/inflate.c",
    "libs/zlib/inftrees.c",
    "libs/zlib/trees.c",
    "libs/zlib/uncompr.c",
    "libs/zlib/zutil.c",
    # libpng 1.6.59 + ARM NEON intrinsics
    "libs/png/png.c",
    "libs/png/pngerror.c",
    "libs/png/pngget.c",
    "libs/png/pngmem.c",
    "libs/png/pngpread.c",
    "libs/png/pngread.c",
    "libs/png/pngrio.c",
    "libs/png/pngrtran.c",
    "libs/png/pngrutil.c",
    "libs/png/pngset.c",
    "libs/png/pngtrans.c",
    "libs/png/pngwio.c",
    "libs/png/pngwrite.c",
    "libs/png/pngwtran.c",
    "libs/png/pngwutil.c",
    "libs/png/arm/arm_init.c",
    "libs/png/arm/filter_neon_intrinsics.c",
    "libs/png/arm/palette_neon_intrinsics.c",
    # minutf8, minzip & stb_vorbis (Ogg Vorbis)
    "libs/minutf8/minutf8.c",
    "libs/minzip/DirUtil.c",
    "libs/minzip/Hash.c",
    "libs/minzip/Inlines.c",
    "libs/minzip/SysUtil.c",
    "libs/minzip/Zip.c",
    "libs/stb_vorbis/stb_vorbis.c",
    # FreeType 2.15.0
    "libs/freetype/autofit/autofit.c",
    "libs/freetype/base/ftbase.c",
    "libs/freetype/base/ftbbox.c",
    "libs/freetype/base/ftbitmap.c",
    "libs/freetype/base/ftdebug.c",
    "libs/freetype/base/ftglyph.c",
    "libs/freetype/base/ftinit.c",
    "libs/freetype/base/ftmm.c",
    "libs/freetype/base/ftstroke.c",
    "libs/freetype/base/ftsynth.c",
    "libs/freetype/base/ftsystem.c",
    "libs/freetype/cff/cff.c",
    "libs/freetype/psaux/psaux.c",
    "libs/freetype/pshinter/pshinter.c",
    "libs/freetype/psnames/psnames.c",
    "libs/freetype/raster/raster.c",
    "libs/freetype/sfnt/sfnt.c",
    "libs/freetype/smooth/smooth.c",
    "libs/freetype/truetype/truetype.c",
    # edify
    "src/edify/expr.c",
    "src/edify/lex.yy.c",
    "src/edify/parser.c",
    # controls
    "src/controls/aroma_controls.c",
    "src/controls/aroma_dialogs.c",
    "src/controls/aroma_appearance_ui.c",
    "src/controls/aroma_control_button.c",
    "src/controls/aroma_control_check.c",
    "src/controls/aroma_control_checkbox.c",
    "src/controls/aroma_control_menubox.c",
    "src/controls/aroma_control_checkopt.c",
    "src/controls/aroma_control_optbox.c",
    "src/controls/aroma_control_textbox.c",
    "src/controls/aroma_control_threads.c",
    "src/controls/aroma_control_imgbutton.c",
    "src/controls/aroma_control_slider.c",
    # libs
    "src/libs/ani_json.c",
    "src/libs/ani_wizard_eval.c",
    "src/libs/aroma_array.c",
    "src/libs/aroma_audio.c",
    "src/libs/aroma_freetype.c",
    "src/libs/aroma_graph.c",
    "src/libs/graph_android.c",
    "src/libs/graph_drm.c",
    "src/libs/aroma_input.c",
    "src/libs/aroma_languages.c",
    "src/libs/aroma_libs.c",
    "src/libs/aroma_memory.c",
    "src/libs/aroma_png.c",
    "src/libs/aroma_zip.c",
    # ui & anf modules
    "src/ui/aui_theme.c",
    "src/ui/aui_props.c",
    "src/ui/aui_pages.c",
    "src/ui/aui_wizard.c",
    "src/anf/anf_fs.c",
    "src/anf/anf_rescue.c",
    # main
    "src/main/aroma_ui.c",
    "src/main/aroma_installer.c",
    "src/main/aroma_log.c",
    "src/main/aroma_settings.c",
    "src/main/aroma_net.c",
    "src/main/aroma_filemanager.c",
    "src/main/aroma_volkey.c",
    "src/main/aroma.c",
]

TARGETS = {
    "arm64": {
        "zig_target": "aarch64-linux-musl",
        "out_name": "aroma_installer-arm64",
        "cflags": ["-D__ARM_NEON__"],
        "extra_srcs": [],
    },
    "arm32": {
        "zig_target": "arm-linux-musleabihf",
        "out_name": "aroma_installer-arm32",
        "cflags": ["-mcpu=cortex_a7", "-D__ARM_NEON__"],
        "extra_srcs": [],
    },
    "x86_64": {
        "zig_target": "x86_64-linux-musl",
        "out_name": "aroma_installer-x86_64",
        "cflags": [],
        "extra_srcs": [],
    },
}

BUILD_VERSION = datetime.datetime.now().strftime("%y.%m")
BUILD_NUM = datetime.datetime.now().strftime("%Y.%m.%d")

COMMON_CFLAGS = [
    "-O2",
    "-static",
    "-std=gnu11",
    "-DFT2_BUILD_LIBRARY=1",
    "-DDARWIN_NO_CARBON",
    "-D_AROMA_NODEBUG",
    "-DAROMA_NAME=\"AROMA-Next-Installer\"",
    f"-DAROMA_VERSION=\"{BUILD_VERSION}\"",
    f"-DAROMA_BUILD=\"{BUILD_NUM}\"",
    "-DAROMA_BUILD_CN=\"NextGen\"",
    "-ffunction-sections",
    "-fdata-sections",
    "-Wno-deprecated-non-prototype",
    "-Wno-implicit-function-declaration",
    "-Wno-int-conversion",
    "-Wno-pointer-sign",
    "-Wno-incompatible-pointer-types",
]


def find_zig(explicit: str | None) -> str:
    if explicit:
        return explicit
    env = os.environ.get("ZIG_EXE")
    if env and Path(env).exists():
        return env
    found = shutil.which("zig")
    if found:
        return found
    raise SystemExit("zig executable not found; pass --zig <path> or set ZIG_EXE")


def compile_target(zig: str, arch: str, cfg: dict) -> Path:
    out_dir = ROOT / "out" / "bin"
    out_dir.mkdir(parents=True, exist_ok=True)
    out_bin = out_dir / cfg["out_name"]

    srcs = [str(ROOT / s) for s in CORE_SRCS + cfg["extra_srcs"]]
    cmd = [
        zig,
        "cc",
        "-target",
        cfg["zig_target"],
        *COMMON_CFLAGS,
        *cfg["cflags"],
        f"-I{ROOT / 'include'}",
        f"-I{ROOT / 'src'}",
        *srcs,
        "-Wl,--gc-sections",
        "-Wl,-s",
        "-lm",
        "-lpthread",
        "-o",
        str(out_bin),
    ]
    print(f"[{arch}] Building {out_bin.name} ({cfg['zig_target']})...")
    res = subprocess.run(cmd, cwd=str(ROOT))
    if res.returncode != 0:
        raise SystemExit(f"Build failed for {arch} (exit {res.returncode})")
    print(f"[{arch}] OK: {out_bin} ({out_bin.stat().st_size} bytes)")
    return out_bin


def build_zip(out_zip: Path, overlay_dir: Path | None, strip_legacy_updater: bool, bins: dict[str, Path]) -> None:
    out_zip.parent.mkdir(parents=True, exist_ok=True)
    assets_dir = ROOT / "assets"

    entries: dict[str, tuple[bytes, int]] = {}

    for p in sorted(assets_dir.rglob("*")):
        if p.is_file():
            rel = p.relative_to(assets_dir).as_posix()
            if rel in ("META-INF/CERT.RSA", "META-INF/CERT.SF", "META-INF/MANIFEST.MF"):
                continue
            if strip_legacy_updater and rel in (
                "META-INF/com/google/android/update-binary-installer",
                "META-INF/com/google/android/updater-script",
            ):
                continue
            mode = 0o755 if rel.endswith((".sh", "update-binary", "update-binary-installer", "sleep")) else 0o644
            entries[rel] = (p.read_bytes(), mode)

    for _, bin_path in bins.items():
        arc = f"META-INF/com/google/android/bin/{bin_path.name}"
        entries[arc] = (bin_path.read_bytes(), 0o755)

    if overlay_dir is not None and overlay_dir.exists():
        for p in sorted(overlay_dir.rglob("*")):
            if p.is_file():
                rel = p.relative_to(overlay_dir).as_posix()
                mode = 0o755 if rel.endswith((".sh", "magisk-installer")) else 0o644
                entries[rel] = (p.read_bytes(), mode)

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for arc in sorted(entries.keys()):
            data, mode = entries[arc]
            zi = zipfile.ZipInfo(arc)
            zi.external_attr = mode << 16
            zf.writestr(zi, data, compress_type=zipfile.ZIP_DEFLATED)

    print(f"[zip] Created {out_zip} ({out_zip.stat().st_size} bytes, {len(entries)} entries)")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--zig", help="Path to zig executable")
    ap.add_argument("--arch", nargs="+", default=["arm64", "arm32"], choices=list(TARGETS.keys()))
    ap.add_argument("--no-zip", action="store_true")
    ap.add_argument("--check-config", nargs="+", metavar="PATH", help="Lint one or more aroma-config / *.edify files and exit")
    args = ap.parse_args()

    if args.check_config:
        all_errs: list[str] = []
        for cp in args.check_config:
            p = Path(cp)
            if p.suffix.lower() in (".json", ".jsonc"):
                all_errs.extend(lint_wizard_json(p))
            else:
                all_errs.extend(lint_aroma_config(p))
        if all_errs:
            for e in all_errs:
                print(f"[lint FAIL] {e}", file=sys.stderr)
            raise SystemExit(1)
        return

    zig = find_zig(args.zig)
    built: dict[str, Path] = {}
    for a in args.arch:
        built[a] = compile_target(zig, a, TARGETS[a])

    if not args.no_zip:
        build_zip(ROOT / "dist" / "AROMA-Next-Installer.zip", None, False, built)
        build_zip(ROOT / "dist" / "AROMA-Next-Magisk-Template.zip", ROOT / "magisk-template", True, built)
        build_zip(ROOT / "dist" / "AROMA-Next-Filemanager.zip", ROOT / "filemanager-template", True, built)
        build_zip(ROOT / "dist" / "AROMA-Next-Demo.zip", ROOT / "demo-template", False, built)


if __name__ == "__main__":
    main()
