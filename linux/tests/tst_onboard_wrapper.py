#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""t9-onboard 包装器测试：背景解析/校验/绘制与回退到系统 onboard 的行为。

所有临时文件仅写入 T9_TEST_TMP；不启动图形界面、不连接 D-Bus、不触碰宿主 XDG 目录。
"""

import contextlib
import importlib.machinery
import importlib.util
import io
import os
import shutil
import stat
import struct
import subprocess
import sys
import types
import zlib

sys.dont_write_bytecode = True

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
MAX_BYTES = 2 * 1024 * 1024


class Harness:
    def __init__(self):
        self.checks = 0
        self.failures = 0

    def check(self, condition, label):
        self.checks += 1
        if not condition:
            self.failures += 1
            sys.stderr.write("FAIL: %s\n" % label)

    def eq(self, actual, expected, label):
        self.checks += 1
        if actual != expected:
            self.failures += 1
            sys.stderr.write("FAIL: %s\n  actual:   %r\n  expected: %r\n"
                             % (label, actual, expected))

    def contains(self, haystack, needle, label):
        self.checks += 1
        if needle not in haystack:
            self.failures += 1
            sys.stderr.write("FAIL: %s\n  %r not in %r\n" % (label, needle, haystack))


def png_chunk(chunk_type, data):
    return (struct.pack(">I", len(data)) + chunk_type + data
            + struct.pack(">I", zlib.crc32(chunk_type + data) & 0xffffffff))


def make_png(width=32, height=16, rgba=(220, 40, 80, 255)):
    row = b"\x00" + bytes(rgba) * width
    raw = row * height
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (PNG_SIGNATURE + png_chunk(b"IHDR", ihdr)
            + png_chunk(b"IDAT", zlib.compress(raw)) + png_chunk(b"IEND", b""))


def write_bytes(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as stream:
        stream.write(data)
    os.chmod(path, mode)


def write_text(path, text, mode=0o644):
    write_bytes(path, text.encode("utf-8"), mode)


def load_wrapper(path):
    loader = importlib.machinery.SourceFileLoader("t9_onboard_under_test", path)
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


def make_test_root(name):
    base = os.environ.get("T9_TEST_TMP", "")
    if not base or not os.path.isabs(base) or os.path.normpath(base) == "/":
        sys.stderr.write("T9_TEST_TMP 未设置或不是合法绝对路径，拒绝运行测试\n")
        sys.exit(2)
    root = os.path.join(os.path.normpath(base), name)
    if os.path.exists(root):
        shutil.rmtree(root)
    os.makedirs(root)
    return root


# ---------------------------------------------------------------------------
# 模块级测试：路径解析、PNG 校验、绘制辅助函数与 monkeypatch
# ---------------------------------------------------------------------------

def test_resolve_path(harness, wrapper):
    harness.eq(wrapper.resolve_background_path({"HOME": "/home/u"}),
               "/home/u/.config/t9linux/onboard-background.png", "HOME 回退")
    harness.eq(wrapper.resolve_background_path(
        {"HOME": "/home/u", "XDG_CONFIG_HOME": "/custom/cfg/"}),
        "/custom/cfg/t9linux/onboard-background.png", "绝对 XDG_CONFIG_HOME")
    harness.eq(wrapper.resolve_background_path(
        {"HOME": "/home/u", "XDG_CONFIG_HOME": "relative"}),
        "/home/u/.config/t9linux/onboard-background.png", "相对 XDG_CONFIG_HOME 回退")
    harness.eq(wrapper.resolve_background_path(
        {"HOME": "/home/u//"}), "/home/u/.config/t9linux/onboard-background.png",
        "HOME 尾斜杠")
    harness.check(wrapper.resolve_background_path({}) is None, "无 HOME/XDG 返回 None")


def test_validate_header(harness, wrapper):
    valid = make_png()
    harness.check(wrapper.validate_png_header(valid) is None, "合法 PNG 头")
    harness.eq(wrapper.validate_png_header(b""), "PNG 数据为空", "空数据")
    harness.contains(wrapper.validate_png_header(b"x" * (MAX_BYTES + 1)),
                     "超过 2 MiB", "超过大小")
    harness.contains(wrapper.validate_png_header(PNG_SIGNATURE + b"x" * 40),
                     "缺少 IHDR", "缺 IHDR")
    harness.contains(wrapper.validate_png_header(b"not-png" + b"x" * 40),
                     "不是有效的 PNG 文件", "签名错误")
    harness.contains(wrapper.validate_png_header(PNG_SIGNATURE + b"1234IHDR" + b"\x00" * 21),
                     "尺寸", "宽高非法")
    huge = PNG_SIGNATURE + png_chunk(
        b"IHDR", struct.pack(">IIBBBBB", 5000, 8, 8, 6, 0, 0, 0)) + png_chunk(b"IEND", b"")
    harness.contains(wrapper.validate_png_header(huge), "5000×8 超过 4096×4096",
                     "超尺寸")


def test_load_background(harness, wrapper, root):
    base = os.path.join(root, "bg")
    harness.eq(wrapper.load_background(None)[0], "none", "空路径")
    harness.eq(wrapper.load_background(os.path.join(base, "absent.png"))[0], "none",
               "背景不存在")

    os.makedirs(base)
    valid_path = os.path.join(base, "valid.png")
    write_bytes(valid_path, make_png(24, 12))
    status, reason, surface = wrapper.load_background(valid_path)
    harness.eq(status, "ready", "合法背景加载")
    harness.eq(reason, "", "合法背景无错误")
    harness.check(surface is not None and surface.get_width() == 24
                  and surface.get_height() == 12, "背景 surface 尺寸")

    bad_path = os.path.join(base, "bad.png")
    write_bytes(bad_path, PNG_SIGNATURE + b"x" * 40)
    status, reason, surface = wrapper.load_background(bad_path)
    harness.eq(status, "unusable", "损坏背景拒绝")
    harness.check(surface is None, "损坏背景无 surface")
    harness.contains(reason, "缺少 IHDR", "损坏背景原因")

    # 头部合法、IDAT 数据损坏：解码失败也要回退而不是崩溃。
    truncated = bytearray(make_png(8, 8))
    idat = truncated.find(b"IDAT")
    for pos in range(idat + 4, idat + 8):
        truncated[pos] ^= 0xFF
    truncated_path = os.path.join(base, "truncated.png")
    write_bytes(truncated_path, bytes(truncated))
    status, reason, surface = wrapper.load_background(truncated_path)
    harness.eq(status, "unusable", "PNG 数据损坏拒绝")
    harness.check(surface is None and bool(reason), "PNG 数据损坏原因")

    oversized_path = os.path.join(base, "oversized.png")
    write_bytes(oversized_path, PNG_SIGNATURE + b"x" * MAX_BYTES)
    status, reason, surface = wrapper.load_background(oversized_path)
    harness.eq(status, "unusable", "超大背景拒绝")
    harness.contains(reason, "超过 2 MiB", "超大背景原因")

    target = os.path.join(base, "target.png")
    write_bytes(target, make_png(8, 8))
    link_path = os.path.join(base, "linked.png")
    os.symlink(target, link_path)
    status, reason, surface = wrapper.load_background(link_path)
    harness.eq(status, "unusable", "符号链接背景拒绝")
    harness.contains(reason, "符号链接", "符号链接背景原因")

    dir_link = os.path.join(base, "linked-dir")
    real_dir = os.path.join(base, "real-dir")
    os.makedirs(real_dir)
    write_bytes(os.path.join(real_dir, "onboard-background.png"), make_png(8, 8))
    os.symlink(real_dir, dir_link)
    status, reason, surface = wrapper.load_background(
        os.path.join(dir_link, "onboard-background.png"))
    harness.eq(status, "unusable", "配置目录符号链接拒绝")
    harness.contains(reason, "配置目录是符号链接", "配置目录符号链接原因")

    dir_path = os.path.join(base, "a-directory")
    os.makedirs(dir_path)
    status, reason, surface = wrapper.load_background(dir_path)
    harness.eq(status, "unusable", "目录背景拒绝")
    harness.contains(reason, "不是常规文件", "目录背景原因")


def test_find_system_onboard(harness, wrapper, root):
    old_dirs = wrapper.STANDARD_PATH_DIRS
    wrapper.STANDARD_PATH_DIRS = ()
    try:
        _test_find_system_onboard_isolated(harness, wrapper, root)
    finally:
        wrapper.STANDARD_PATH_DIRS = old_dirs


def _test_find_system_onboard_isolated(harness, wrapper, root):
    base = os.path.join(root, "find")
    self_dir = os.path.join(base, "selfbin")
    real_dir = os.path.join(base, "realbin")
    os.makedirs(self_dir)
    os.makedirs(real_dir)
    self_copy = os.path.join(self_dir, "t9-onboard")
    shutil.copyfile(wrapper.__file__, self_copy)
    os.chmod(self_copy, 0o755)
    os.symlink(self_copy, os.path.join(self_dir, "onboard"))
    write_bytes(os.path.join(real_dir, "onboard"), b"#!/bin/sh\nexit 0\n", 0o755)
    env = {"PATH": self_dir + os.pathsep + real_dir}
    harness.eq(wrapper.find_system_onboard(env, self_copy),
               os.path.join(real_dir, "onboard"), "跳过自身软链接")
    os.unlink(os.path.join(real_dir, "onboard"))
    write_bytes(os.path.join(real_dir, "onboard"), b"#!/bin/sh\nexit 0\n", 0o644)
    harness.check(wrapper.find_system_onboard(env, self_copy) is None,
                  "忽略不可执行的 onboard")
    os.unlink(os.path.join(real_dir, "onboard"))
    os.makedirs(os.path.join(real_dir, "onboard"))
    harness.check(wrapper.find_system_onboard(env, self_copy) is None,
                  "忽略目录形式的 onboard")
    harness.check(wrapper.find_system_onboard({"PATH": real_dir}, self_copy) is None,
                  "PATH 无 onboard 且无标准目录")


class FakePattern:
    def __init__(self):
        self.filter_value = 0

    def set_filter(self, value):
        self.filter_value = value

    def get_filter(self):
        return 0


class FakeContext:
    def __init__(self):
        self.calls = []
        self.painted = 0
        self.clipped = 0
        self.frame_calls = 0
        self.rectangles = []
        self.arcs = []
        self.translate_args = None
        self.scale_args = None

    def save(self):
        self.calls.append("save")

    def restore(self):
        self.calls.append("restore")

    def new_path(self):
        self.calls.append("new_path")

    def move_to(self, *args):
        self.calls.append("move_to")

    def line_to(self, *args):
        self.calls.append("line_to")

    def arc(self, *args):
        self.arcs.append(args)

    def close_path(self):
        self.calls.append("close_path")

    def rectangle(self, *args):
        self.rectangles.append(args)
        self.calls.append("rectangle")

    def clip(self):
        self.clipped += 1

    def translate(self, *args):
        self.translate_args = args

    def scale(self, *args):
        self.scale_args = args

    def set_source_surface(self, surface, x, y):
        self.calls.append(("set_source_surface", surface, x, y))

    def get_source(self):
        return FakePattern()

    def paint(self):
        self.painted += 1

    def draw_keyboard_frame(self, context, lod):
        self.frame_calls += 1


class FakeRect:
    x = 10
    y = 20
    w = 200
    h = 120


class FakeSurface:
    def get_width(self):
        return 64

    def get_height(self):
        return 32


def test_draw_helpers(harness, wrapper):
    context = FakeContext()
    wrapper._rounded_rect_path(context, 10, 20, 200, 120, 12)
    harness.check(len(context.arcs) == 4 and "close_path" in context.calls,
                  "圆角路径 4 段 arc")
    context = FakeContext()
    wrapper._rounded_rect_path(context, 0, 0, 100, 100, 0)
    harness.eq(context.rectangles, [(0, 0, 100, 100)], "圆角为 0 走矩形")
    harness.eq(context.arcs, [], "圆角为 0 无 arc")

    view = types.SimpleNamespace(
        get_keyboard_frame_rect=lambda: FakeRect(),
        can_draw_frame=lambda: True,
        draw_keyboard_frame=lambda ctx, lod: None)
    harness.eq(wrapper._frame_rect(view), (10.0, 20.0, 200.0, 120.0), "frame rect")
    harness.check(wrapper._frame_rect(types.SimpleNamespace()) is None, "无 frame rect")
    harness.check(wrapper._frame_rect(
        types.SimpleNamespace(get_keyboard_frame_rect=lambda: types.SimpleNamespace(
            x=float("nan"), y=0, w=1, h=1))) is None, "非法 frame rect")

    config = types.SimpleNamespace(CORNER_RADIUS=12, xid_mode=False)
    layout_module = types.SimpleNamespace(config=config)
    harness.check(wrapper._frame_is_drawn(view, layout_module, True), "frame 已绘制")
    harness.check(not wrapper._frame_is_drawn(view, layout_module, False),
                  "未绘制 frame（decorated False）")
    config.xid_mode = True
    harness.check(not wrapper._frame_is_drawn(view, layout_module, True), "xid 模式不画 frame")
    config.xid_mode = False

    # 有 frame：圆角裁剪、cover 缩放/居中、paint，并重绘 frame 边线。
    draw_view = types.SimpleNamespace(
        get_keyboard_frame_rect=lambda: FakeRect(),
        can_draw_frame=lambda: True,
        draw_keyboard_frame=lambda ctx, lod: setattr(ctx, "frame_calls", ctx.frame_calls + 1))
    ctx = FakeContext()
    painted = wrapper.draw_background_image(draw_view, ctx, FakeSurface(), layout_module, True,
                                            7)
    harness.check(painted, "背景绘制成功")
    harness.eq(ctx.painted, 1, "背景 paint 一次")
    harness.eq(ctx.frame_calls, 1, "frame 重绘一次")
    harness.eq(ctx.clipped, 1, "一次裁剪")
    harness.eq(ctx.arcs and len(ctx.arcs), 4, "圆角裁剪使用 4 段 arc")
    harness.eq(ctx.rectangles, [], "有 frame 不使用矩形裁剪")
    harness.eq(ctx.translate_args, (10.0 + (200.0 - 64.0 * 3.75) / 2.0,
                                    20.0 + (120.0 - 32.0 * 3.75) / 2.0),
               "cover 居中平移")
    harness.eq(ctx.scale_args, (3.75, 3.75), "cover 缩放")
    harness.check(any(isinstance(call, tuple) and call[0] == "set_source_surface"
                      for call in ctx.calls), "set_source_surface 调用")

    # 无 frame（xid 或装饰关闭）：矩形裁剪、不重绘 frame。
    config.xid_mode = True
    draw_view2 = types.SimpleNamespace(
        get_keyboard_frame_rect=lambda: FakeRect(),
        can_draw_frame=lambda: True,
        draw_keyboard_frame=lambda ctx, lod: None)
    ctx2 = FakeContext()
    painted2 = wrapper.draw_background_image(draw_view2, ctx2, FakeSurface(), layout_module,
                                             True, 0)
    harness.check(painted2, "xid 模式仍绘制背景")
    harness.eq(ctx2.clipped, 1, "xid 模式一次裁剪")
    harness.eq(ctx2.rectangles, [(10.0, 20.0, 200.0, 120.0)], "xid 模式矩形裁剪")
    harness.eq(ctx2.frame_calls, 0, "xid 模式不重绘 frame")
    config.xid_mode = False

    harness.check(not wrapper.draw_background_image(draw_view, FakeContext(), None,
                                                    layout_module, True, 0), "无 surface 不绘制")
    harness.check(not wrapper.draw_background_image(
        types.SimpleNamespace(), FakeContext(), FakeSurface(), layout_module, True, 0),
        "无 frame rect 不绘制")


def test_install_patch(harness, wrapper):
    events = []

    class FakeLayoutView:
        def _draw_background(self, context, lod):
            events.append(("original", lod))
            return True

    layout_module = types.SimpleNamespace(
        LayoutView=FakeLayoutView,
        config=types.SimpleNamespace(CORNER_RADIUS=8, xid_mode=False))

    surface1 = FakeSurface()
    original = wrapper.install_background_patch(layout_module, surface1)
    harness.check(original is FakeLayoutView._draw_background or callable(original),
                  "patch 返回原方法")
    harness.check(getattr(FakeLayoutView, "_t9_background_patch_installed"), "patch 标记")
    harness.check(original is getattr(FakeLayoutView, "_t9_background_original_draw_background"),
                  "保存原方法")
    view = FakeLayoutView()
    view.get_keyboard_frame_rect = lambda: FakeRect()
    view.can_draw_frame = lambda: True
    view.draw_keyboard_frame = lambda ctx, lod: setattr(ctx, "frame_calls", ctx.frame_calls + 1)
    context = FakeContext()
    harness.check(view._draw_background(context, 5), "patched 返回原返回值")
    harness.eq(events, [("original", 5)], "先调用原 _draw_background")
    harness.eq(context.painted, 1, "patched 后绘制背景")
    harness.eq(context.frame_calls, 1, "patched 后重绘 frame")

    # 重复 patch 只更新 surface，不重复包装。
    surface2 = FakeSurface()
    original2 = wrapper.install_background_patch(layout_module, surface2)
    harness.eq(original2, original, "重复 patch 返回原方法")
    harness.eq(FakeLayoutView._t9_background_surface, surface2, "重复 patch 更新 surface")
    context2 = FakeContext()
    view._draw_background(context2, 6)
    harness.eq(context2.painted, 1, "重复 patch 仍只绘制一次")

    # 绘制异常只警告一次，保留原背景并继续运行。
    class RaisingView(FakeLayoutView):
        def get_keyboard_frame_rect(self):
            raise RuntimeError("bad rect")

    layout_module_raise = types.SimpleNamespace(
        LayoutView=RaisingView,
        config=types.SimpleNamespace(CORNER_RADIUS=8, xid_mode=False))
    wrapper.install_background_patch(layout_module_raise, FakeSurface())
    raising = RaisingView()
    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        harness.check(raising._draw_background(FakeContext(), 1), "异常时保留原返回值")
        harness.check(raising._draw_background(FakeContext(), 2), "再次调用仍返回")
    text = stderr.getvalue()
    harness.contains(text, "绘制软键盘背景失败", "绘制异常警告")
    harness.eq(text.count("绘制软键盘背景失败"), 1, "绘制异常只警告一次")


# ---------------------------------------------------------------------------
# 端到端测试：真实运行包装器子进程，使用假 onboard/Onboard 夹具
# ---------------------------------------------------------------------------

def make_fixture(root, wrapper, name, with_gtk_mode=None, with_background=None):
    base = os.path.join(root, name)
    shutil.rmtree(base, ignore_errors=True)
    dirs = {key: os.path.join(base, key) for key in (
        "home", "xdg_config", "xdg_data", "xdg_cache", "runtime", "bin", "marker", "tmp")}
    for key, path in dirs.items():
        os.makedirs(path)
    os.chmod(dirs["runtime"], 0o700)
    dirs["marker"] = os.path.join(base, "marker.txt")
    write_text(dirs["marker"], "")

    write_text(os.path.join(dirs["bin"], "onboard"),
               "#!/bin/sh\nprintf 'fallback:%s\\n' \"$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n",
               0o755)

    pkg = os.path.join(base, "pypath")
    onboard_pkg = os.path.join(pkg, "Onboard")
    write_text(os.path.join(onboard_pkg, "__init__.py"), "")
    write_text(os.path.join(onboard_pkg, "Exceptions.py"),
               "def chain_handler(exc_type, exc_value, exc_tb):\n"
               "    import sys\n"
               "    sys.__excepthook__(exc_type, exc_value, exc_tb)\n")
    write_text(os.path.join(onboard_pkg, "LayoutView.py"), """# fake Onboard.LayoutView
import os, sys

class _Config:
    CORNER_RADIUS = 12
    xid_mode = False

config = _Config()

class _Rect:
    x = 10
    y = 20
    w = 200
    h = 120

def _log(line):
    with open(os.environ["T9_TEST_MARKER"], "a", encoding="utf-8") as stream:
        stream.write(line + "\\n")

class LayoutView:
    def __init__(self):
        self.frame_calls = 0
    def _draw_background(self, context, lod):
        _log("original lod=%s" % lod)
        return True
    def get_keyboard_frame_rect(self):
        return _Rect()
    def can_draw_frame(self):
        return True
    def draw_keyboard_frame(self, context, lod):
        self.frame_calls += 1
        _log("frame lod=%s" % lod)
""")
    write_text(os.path.join(onboard_pkg, "OnboardGtk.py"), """# fake Onboard.OnboardGtk
import os, sys
from Onboard import LayoutView

class _Pattern:
    def set_filter(self, value):
        pass
    def get_filter(self):
        return 0

class _Context:
    def __init__(self):
        self.calls = []
        self.painted = 0
    def save(self): self.calls.append("save")
    def restore(self): self.calls.append("restore")
    def new_path(self): self.calls.append("new_path")
    def move_to(self, *args): self.calls.append("move_to")
    def line_to(self, *args): self.calls.append("line_to")
    def arc(self, *args): self.calls.append("arc")
    def close_path(self): self.calls.append("close_path")
    def rectangle(self, *args): self.calls.append("rectangle")
    def clip(self): self.calls.append("clip")
    def translate(self, *args): self.calls.append("translate")
    def scale(self, *args): self.calls.append("scale")
    def set_source_surface(self, surface, x, y): self.calls.append("source")
    def get_source(self): return _Pattern()
    def paint(self):
        self.painted += 1
        self.calls.append("paint")

class OnboardGtk:
    def __init__(self):
        with open(os.environ["T9_TEST_MARKER"], "a", encoding="utf-8") as stream:
            stream.write("gtk argv0=%s args=%s patched=%s\\n" % (
                sys.argv[0], " ".join(sys.argv[1:]),
                bool(getattr(LayoutView.LayoutView, "_t9_background_patch_installed", False))))
            stream.write("gtk fixed_dbus=%s\\n" % ("--xid" in sys.argv))
        mode = os.environ.get("T9_TEST_GTK_MODE", "record")
        if mode == "draw":
            view = LayoutView.LayoutView()
            context = _Context()
            decorated = view._draw_background(context, 7)
            with open(os.environ["T9_TEST_MARKER"], "a", encoding="utf-8") as stream:
                stream.write("draw decorated=%s frame_calls=%s painted=%s clip=%s rounded=%s\\n" % (
                    decorated, view.frame_calls, context.painted,
                    context.calls.count("clip"), context.calls.count("arc")))
        elif mode == "fail":
            raise RuntimeError("simulated gtk failure")
""")
    env = {
        "HOME": dirs["home"],
        "XDG_CONFIG_HOME": dirs["xdg_config"],
        "XDG_DATA_HOME": dirs["xdg_data"],
        "XDG_CACHE_HOME": dirs["xdg_cache"],
        "XDG_RUNTIME_DIR": dirs["runtime"],
        "PATH": dirs["bin"] + ":/usr/bin:/bin",
        "PYTHONPATH": pkg,
        "PYTHONDONTWRITEBYTECODE": "1",
        "LANG": "C.UTF-8",
        "LC_ALL": "C.UTF-8",
        "TMPDIR": dirs["tmp"],
        "T9_TEST_MARKER": dirs["marker"],
    }
    if with_gtk_mode:
        env["T9_TEST_GTK_MODE"] = with_gtk_mode
    background = os.path.join(dirs["xdg_config"], "t9linux", "onboard-background.png")
    if with_background is not None:
        os.makedirs(os.path.dirname(background), exist_ok=True)
        write_bytes(background, with_background)
    return {"base": base, "dirs": dirs, "env": env, "background": background,
            "marker": dirs["marker"]}


def run_wrapper(wrapper, fixture, args, timeout=15):
    return subprocess.run([wrapper] + list(args), env=fixture["env"], cwd=fixture["base"],
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                          timeout=timeout)


def marker_text(fixture):
    with open(fixture["marker"], "r", encoding="utf-8") as stream:
        return stream.read()


def test_wrapper_e2e(harness, wrapper, wrapper_path, root):
    args = ["--layout", "xiaobai-t9", "--size", "380x413"]
    harness.check(os.access(wrapper_path, os.X_OK), "包装器自身可执行")

    # 1) 无背景：直接等价系统 onboard，原样透传参数。
    fixture = make_fixture(root, wrapper, "e2e-no-bg")
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "无背景退出码")
    harness.eq(result.stderr, "", "无背景无警告")
    harness.eq(marker_text(fixture), "fallback:--layout xiaobai-t9 --size 380x413\n",
               "无背景回退系统 onboard 并透传参数")

    # 2) 非法签名背景：明确警告并回退。
    fixture = make_fixture(root, wrapper, "e2e-bad-png",
                           with_background=b"not-png" + b"x" * 40)
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "损坏背景退出码")
    harness.contains(result.stderr, "不是有效的 PNG 文件", "损坏背景警告")
    harness.contains(result.stderr, "回退到系统 onboard", "损坏背景回退提示")
    harness.check("fallback:--layout xiaobai-t9 --size 380x413" in marker_text(fixture),
                  "损坏背景回退执行")

    # 3) 符号链接背景：拒绝并回退。
    fixture = make_fixture(root, wrapper, "e2e-symlink-bg")
    target = os.path.join(fixture["base"], "target.png")
    write_bytes(target, make_png(16, 8))
    os.makedirs(os.path.dirname(fixture["background"]), exist_ok=True)
    os.symlink(target, fixture["background"])
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "符号链接退出码")
    harness.contains(result.stderr, "背景文件是符号链接，不会被读取", "符号链接警告")
    harness.check("fallback:" in marker_text(fixture), "符号链接回退执行")

    # 4) 超大尺寸背景：拒绝并回退。
    huge = PNG_SIGNATURE + png_chunk(
        b"IHDR", struct.pack(">IIBBBBB", 5000, 8, 8, 6, 0, 0, 0)) + png_chunk(b"IEND", b"")
    fixture = make_fixture(root, wrapper, "e2e-huge-dims", with_background=huge)
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "超尺寸背景退出码")
    harness.contains(result.stderr, "超过 4096×4096", "超尺寸背景警告")
    harness.check("fallback:" in marker_text(fixture), "超尺寸背景回退执行")

    # 5) 合法背景：加载假 Onboard，补丁生效，背景被绘制且重绘 frame。
    fixture = make_fixture(root, wrapper, "e2e-valid-bg", with_gtk_mode="draw",
                           with_background=make_png(64, 32))
    result = run_wrapper(wrapper_path, fixture, args + ["--xid"])
    harness.eq(result.returncode, 0, "合法背景退出码")
    harness.eq(result.stderr, "", "合法背景无警告")
    text = marker_text(fixture)
    harness.contains(text, "gtk argv0=" + fixture["dirs"]["bin"] + "/onboard",
                     "Onboard 以系统 onboard 身份启动")
    harness.contains(text, "args=--layout xiaobai-t9 --size 380x413 --xid",
                     "参数原样透传")
    harness.contains(text, "patched=True", "背景补丁已安装")
    harness.contains(text, "gtk fixed_dbus=True", "附加参数保留")
    harness.contains(text, "draw decorated=True frame_calls=1 painted=1 clip=1",
                     "背景绘制并重绘 frame")
    harness.check("fallback:" not in text, "合法背景不走回退")
    # 背景文件只读：校验前后字节不变。
    with open(fixture["background"], "rb") as stream:
        harness.eq(stream.read(), make_png(64, 32), "背景文件未被修改")

    # 6) 带背景启动失败：警告并回退系统 onboard（无自定义背景）。
    fixture = make_fixture(root, wrapper, "e2e-gtk-fail", with_gtk_mode="fail",
                           with_background=make_png(32, 16))
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "GTK 启动失败退出码")
    harness.contains(result.stderr, "启动带背景的 Onboard 失败", "GTK 启动失败警告")
    harness.check("fallback:--layout xiaobai-t9 --size 380x413" in marker_text(fixture),
                  "GTK 启动失败回退执行")

    # 7) PATH 中 onboard 指向包装器自身：跳过自身并找到真正的 onboard。
    base = os.path.join(root, "e2e-self-skip")
    shutil.rmtree(base, ignore_errors=True)
    self_dir = os.path.join(base, "self")
    real_dir = os.path.join(base, "real")
    cfg = os.path.join(base, "config")
    os.makedirs(self_dir)
    os.makedirs(real_dir)
    os.makedirs(cfg)
    self_copy = os.path.join(self_dir, "t9-onboard")
    shutil.copyfile(wrapper_path, self_copy)
    os.chmod(self_copy, 0o755)
    os.symlink("t9-onboard", os.path.join(self_dir, "onboard"))
    marker = os.path.join(base, "marker.txt")
    write_text(marker, "")
    write_text(os.path.join(real_dir, "onboard"),
               "#!/bin/sh\nprintf 'real:%s\\n' \"$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n", 0o755)
    env = dict(os.environ)
    env.update({
        "HOME": base,
        "XDG_CONFIG_HOME": cfg,
        "PATH": self_dir + os.pathsep + real_dir,
        "T9_TEST_MARKER": marker,
        "PYTHONDONTWRITEBYTECODE": "1",
        "TMPDIR": base,
    })
    result = subprocess.run([self_copy] + args, env=env, cwd=base,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                            timeout=15)
    harness.eq(result.returncode, 0, "自身跳过退出码")
    harness.eq(result.stderr, "", "自身跳过无警告")
    harness.eq(marker_text({"marker": marker}),
               "real:--layout xiaobai-t9 --size 380x413\n", "跳过自身后执行真实 onboard")

    # 8) 无系统 onboard：明确报错、非零退出且不执行任何其他程序（隔离标准目录）。
    old_find = wrapper.find_system_onboard
    wrapper.find_system_onboard = lambda *args, **kwargs: None
    stderr = io.StringIO()
    try:
        with contextlib.redirect_stderr(stderr):
            code = wrapper.main(args)
    finally:
        wrapper.find_system_onboard = old_find
    harness.eq(code, 127, "缺少 onboard 退出码")
    harness.contains(stderr.getvalue(), "未找到系统 onboard 可执行文件", "缺少 onboard 警告")


def main():
    harness = Harness()
    if len(sys.argv) < 2:
        sys.stderr.write("用法：tst_onboard_wrapper.py <t9-onboard 路径>\n")
        return 2
    wrapper_path = os.path.abspath(sys.argv[1])
    harness.check(os.path.isfile(wrapper_path), "包装器脚本存在")
    wrapper = load_wrapper(wrapper_path)
    root = make_test_root("tst_onboard_wrapper")
    test_resolve_path(harness, wrapper)
    test_validate_header(harness, wrapper)
    test_load_background(harness, wrapper, root)
    test_find_system_onboard(harness, wrapper, root)
    test_draw_helpers(harness, wrapper)
    test_install_patch(harness, wrapper)
    test_wrapper_e2e(harness, wrapper, wrapper_path, root)
    print("tst_onboard_wrapper: %d checks, %d failures" % (harness.checks, harness.failures))
    return 0 if harness.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
