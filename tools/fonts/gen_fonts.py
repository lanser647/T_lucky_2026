"""Generate static LVGL subsets from Noto Sans CJK SC Bold 2.004."""
# 字体资源生成脚本，负责把原始字体转换成 LVGL 可以直接使用的 C 语言字体文件；
# tools/fonts/characters.txt(gen_fonts.py 会读取它，提取所有不重复的字符，再生成 ui_zh_20.c)
# 先修改 tools/fonts/characters.txt，再在工程根目录执行python3 tools/fonts/gen_fonts.py
import argparse
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from fontTools.ttLib import TTFont


HERE = Path(__file__).resolve().parent
UI = HERE.parents[1] / "main/ui"
OUTPUT = UI / "assets/fonts"
SOURCE = Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc")
VERSION = "1.5.3"


def find_converter():
    """Use the pinned converter locally, including an existing npx installation."""
    local = shutil.which("lv_font_conv")
    candidates = [Path(local)] if local else []
    candidates.extend(sorted(Path.home().glob(".npm/_npx/*/node_modules/.bin/lv_font_conv")))
    for path in candidates:
        if subprocess.check_output([path, "--version"], text=True).strip() == VERSION:
            return path
    raise SystemExit(f"Need lv_font_conv@{VERSION} on PATH or in the npx cache")


def require_glyphs(name, required, available):
    missing = set(required) - set(available)
    if missing:
        details = " ".join(f"{c!r} U+{ord(c):04X}" for c in sorted(missing))
        raise SystemExit(f"{name} missing: {details}")


def check_ui(fonts):
    # Check the current FeatureItem rows and literal clock labels.
    code = (UI / "ui.cpp").read_text(encoding="utf-8")
    labels = re.findall(r'^\s*\{"([^"]+)",\s*\w+App::open\b', code, re.M)
    if len(labels) != 6:
        raise SystemExit("Check FeatureItem format in ui.cpp")
    require_glyphs("ui_zh_20", "".join(labels), fonts["ui_zh_20"])
    battery = UI.parents[1] / "components/lvgl__lvgl/src/font/lv_font_montserrat_18.c"
    builtin = glyphs_in(battery.read_text(encoding="utf-8"))
    sources = {**fonts, "lv_font_montserrat_18": builtin}
    code = (UI / "pages/clock_page.cpp").read_text(encoding="utf-8")
    calls = re.findall(r'^\s*view\.\w+ = createLabel\(\w+,\s*"([^"]*)",\s*&(\w+)', code, re.M)
    if len(calls) != 4:
        raise SystemExit("Check clock label format in clock_page.cpp")
    for text, name in calls:
        require_glyphs(name, text, sources[name])

    # 页面文案还包括状态表、格式串和四种木鱼模式，不能只看 createLabel。
    for page in ("pomodoro_page.cpp", "wooden_fish_page.cpp", "game_2048_page.cpp", "timer_page.cpp",
                 "alarm_page.cpp", "alarm_edit_page.cpp", "../reminder_view.cpp", "settings_page.cpp", "about_page.cpp",
                 "clock_page.cpp", "boot_page.cpp", "blessing_page.cpp", "time_sync_page.cpp", "../toast.cpp",
                 "../system_controls.cpp", "../../modules/power/power_manager.cpp"):
        code = (UI / "pages" / page).read_text(encoding="utf-8")
        for text in re.findall(r'"([^"\n]+)"', code):
            if re.search(r"[\u4e00-\u9fff]", text) or re.fullmatch(r"(?:Bug )?[+-]\d+", text):
                require_glyphs(page, re.sub(r"%lu|%[0-9.]*[csudf]|\\n", "", text), fonts["ui_zh_20"])
    require_glyphs("ui_zh_28", "生日快乐~For 静静：×", fonts["ui_zh_28"])
    require_glyphs("ui_zh_20", "XYZ m/s² °/s ℃ USB mV Flash PSRAM MB <hms", fonts["ui_zh_20"])
    digits = "0123456789"
    require_glyphs("ui_zh_20", digits, fonts["ui_zh_20"])
    for size in (36, 48, 76):
        name = f"clock_digits_{size}"
        require_glyphs(name, digits + ":", fonts[name])
    counts = battery.with_name("lv_font_montserrat_28.c")
    require_glyphs(counts.name, digits, glyphs_in(counts.read_text(encoding="utf-8")))


def glyphs_in(code):
    return {chr(int(cp, 16)) for cp in re.findall(r'/\* U\+([0-9A-Fa-f]+) ', code)}


def center_clock_marks(code, size):
    # Digit faces use a 1 px baseline. Center the dash and colon on the digits.
    line, marks = {"36": (28, [(8, 22)]),
                   "48": (38, [(14, 6), (10, 28)]),
                   "76": (59, [(22, 9), (15, 44)])}[size]
    for width, height in marks:
        pattern = rf"(\.box_w = {width}, \.box_h = {height}, \.ofs_x = -?\d+, \.ofs_y = )-?\d+"
        offset = (line - height) // 2 - 1
        code, count = re.subn(pattern, rf"\g<1>{offset}", code)
        if count != 1:
            raise SystemExit("Check clock digit punctuation metrics")
    return code


def gb2312_study_chars():
    """Standard GB2312 Level 1 + Level 2 Hanzi (6763) + printable ASCII + common Chinese punctuation."""
    chars = {chr(cp) for cp in range(0x20, 0x7F)}
    chars.update("、。·—‘’“”《》【】（）！？：；，～")
    for hi in range(0xB0, 0xF8):
        for lo in range(0xA1, 0xFF):
            if hi == 0xD7 and lo >= 0xFA:
                continue
            try:
                chars.add(bytes([hi, lo]).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return chars


def format_ranges(chars):
    cps = sorted(ord(c) for c in chars)
    parts = []
    start = prev = cps[0]
    for cp in cps[1:]:
        if cp == prev + 1:
            prev = cp
        else:
            parts.append(f"0x{start:04X}" if start == prev else f"0x{start:04X}-0x{prev:04X}")
            start = prev = cp
    parts.append(f"0x{start:04X}" if start == prev else f"0x{start:04X}-0x{prev:04X}")
    return ",".join(parts)


def generate(converter, directory, source, name, chars, compress=False):
    size = name.rsplit("_", 1)[1]
    filename = f"{name}.c"
    ranges = format_ranges(chars)
    cmd = [converter, "--font", source.name, "--size", size, "--bpp", "4",
           "--format", "lvgl", "--lv-include", "lvgl.h", "--range", ranges, "-o", filename]
    if not compress:
        cmd.insert(7, "--no-compress")
    subprocess.run(cmd, cwd=directory, check=True)
    code = (directory / filename).read_text(encoding="utf-8")
    if not compress:
        require_glyphs(filename, chars, glyphs_in(code))
    if name.startswith("clock_digits_"):
        code = center_clock_marks(code, size)
    size_kb = len(code.encode("utf-8")) / 1024.0
    print(f"{filename}: {len(chars)} glyphs ({'RLE' if compress else 'raw'}, src {size_kb:.1f} KiB)")
    return ("/* Noto Sans CJK SC Bold 2.004 subset. Copyright 2014-2021 Adobe.\n"
            " * SIL OFL 1.1, see OFL.txt. Generated by tools/fonts/gen_fonts.py. */\n"
            + code.rstrip() + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path, default=SOURCE, help="Bold TTC or SC Bold OTF")
    parser.add_argument("--no-study", action="store_true", help="Skip regenerating ui_study_zh_20.c")
    args = parser.parse_args()

    # Keep spaces inside phrases. Neither comments nor logs extend the subset.
    text = (HERE / "characters.txt").read_text(encoding="utf-8")
    fonts = {"ui_zh_20": set("".join(text.splitlines())), "ui_zh_28": set("生日快乐~For 静静：×"),
             "clock_digits_48": set("0123456789-:"), "clock_digits_36": set("0123456789:"),
             "clock_digits_76": set("0123456789-:")}
    check_ui(fonts)
    study_chars = gb2312_study_chars()
    converter = find_converter()
    with TemporaryDirectory() as temp:
        directory = Path(temp)
        source = directory / "NotoSansCJKsc-Bold.otf"
        face = 2 if args.font.suffix.lower() == ".ttc" else -1
        with TTFont(args.font, fontNumber=face, recalcBBoxes=False, recalcTimestamp=False) as font:
            if (font["name"].getDebugName(6) != source.stem or
                    not font["name"].getDebugName(5).startswith("Version 2.004")):
                parser.error("Expected Noto Sans CJK SC Bold 2.004")
            cmap = font.getBestCmap()
            available = {chr(cp) for cp, glyph in cmap.items() if glyph != ".notdef"}
            for chars in fonts.values():
                require_glyphs(source.name, chars, available)
            study_chars &= available
            font.save(source)

        # Validate all conversions before replacing either checked-in file.
        results = {name: generate(converter, directory, source, name, chars, compress=False)
                   for name, chars in fonts.items()}
        if not args.no_study:
            # 双核 SW 绘制下 LVGL 9.4 压缩字库存在全局 font_rle 竞态，使用非压缩 4bpp。
            results["ui_study_zh_20"] = generate(
                converter, directory, source, "ui_study_zh_20", study_chars, compress=False
            )
        for name, code in results.items():
            (OUTPUT / f"{name}.c").write_text(code, encoding="utf-8")


if __name__ == "__main__":
    main()
