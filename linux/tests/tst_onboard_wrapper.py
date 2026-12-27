#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""t9-onboard 包装器测试：背景解析/校验/绘制与回退到系统 onboard 的行为。

所有临时文件仅写入 T9_TEST_TMP；不启动图形界面、不连接 D-Bus、不触碰宿主 XDG 目录。
"""

import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import json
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
FIXTURE_LAYOUT = (b'<?xml version="1.0" encoding="UTF-8"?>\n'
                  b'<keyboard id="xiaobai-t9" format="3.2" section="user">\n'
                  b'  <include file="key_defs.xml"/>\n'
                  b'  <box border="0" spacing="0" orientation="vertical">\n'
                  b'    <panel filename="xiaobai-t9.svg">\n'
                  b'      <key id="move" group="t9-toolbar" svg_id="key-move"/>\n'
                  b'    </panel>\n'
                  b'  </box>\n'
                  b'</keyboard>\n')
FIXTURE_SVG = (b'<?xml version="1.0" encoding="UTF-8"?>\n'
               b'<svg xmlns="http://www.w3.org/2000/svg" width="380" height="413">\n'
               b'  <rect id="key-move" x="131.00" y="8.00" width="118.00" height="36.00"/>\n'
               b'</svg>\n')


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


def write_resources(path, layout=FIXTURE_LAYOUT, svg=FIXTURE_SVG):
    os.makedirs(path, exist_ok=True)
    if layout is not None:
        write_bytes(os.path.join(path, "xiaobai-t9.onboard"), layout)
    if svg is not None:
        write_bytes(os.path.join(path, "xiaobai-t9.svg"), svg)
    return path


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


def make_runtime_bundle(root, name="rime-lua", version="1.4.0+dfsg1-2+lua5.3.6",
                        fcitx=b"fcitx-rime-bytes", librime=b"librime-bytes"):
    directory = os.path.join(root, name)
    shutil.rmtree(directory, ignore_errors=True)
    os.makedirs(directory)
    write_bytes(os.path.join(directory, "fcitx-rime.so"), fcitx)
    write_bytes(os.path.join(directory, "librime.so.1.4.0"), librime)
    os.symlink("librime.so.1.4.0", os.path.join(directory, "librime.so.1"))
    os.chmod(os.path.join(directory, "fcitx-rime.so"), 0o755)
    os.chmod(os.path.join(directory, "librime.so.1.4.0"), 0o755)
    manifest = {
        "schema": 1, "name": "t9-rime-lua", "framework": "fcitx4",
        "version": version, "librime": "1.4.0", "lua": "5.3.6", "fcitx-rime": "0.3.2",
        "files": [
            {"name": "fcitx-rime.so", "size": len(fcitx),
             "sha256": hashlib.sha256(fcitx).hexdigest()},
            {"name": "librime.so.1", "size": len(librime),
             "sha256": hashlib.sha256(librime).hexdigest()},
            {"name": "librime.so.1.4.0", "size": len(librime),
             "sha256": hashlib.sha256(librime).hexdigest()},
        ],
    }
    write_text(os.path.join(directory, "manifest.json"),
               json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
    return directory


def test_runtime_helpers(harness, wrapper, root):
    base = os.path.join(root, "runtime-helpers")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    bundle_dir = make_runtime_bundle(base, "bundle")
    empty_root = os.path.join(base, "sysroot-empty")
    os.makedirs(empty_root)

    env = {
        "HOME": os.path.join(base, "home"),
        "XDG_CONFIG_HOME": os.path.join(base, "config"),
        "XDG_DATA_HOME": os.path.join(base, "data"),
        "T9_RIME_SYSTEM_ROOT": empty_root,
        "PATH": "/nonexistent-bin",
    }
    os.makedirs(env["XDG_CONFIG_HOME"])
    os.makedirs(env["XDG_DATA_HOME"])

    harness.eq(wrapper.resolve_rime_runtime_dir({"T9_RIME_RUNTIME_DIR": bundle_dir + "/"}),
               bundle_dir, "Rime 运行库显式目录")
    harness.eq(wrapper.resolve_rime_runtime_dir({}, "/opt/t9/bin/t9-onboard"), "",
               "无随包目录时返回空")
    harness.check(not wrapper._fcitx4_rime_available(env), "隔离根目录未检测到 fcitx4")
    status, _ = wrapper.deploy_rime_runtime(env, resource_dir=bundle_dir)
    harness.eq(status, "skipped", "非 fcitx4 跳过运行库部署")

    ok, reason, bundle = wrapper.inspect_rime_runtime_bundle(bundle_dir)
    harness.check(ok, "合法运行库清单通过：%s" % reason)
    harness.eq(bundle["version"], "1.4.0+dfsg1-2+lua5.3.6", "运行库版本")
    harness.eq(len(bundle["files"]), 3, "运行库文件数")

    bad_dir = make_runtime_bundle(base, "bundle-bad")
    write_bytes(os.path.join(bad_dir, "fcitx-rime.so"), b"tampered-bytes!!")
    ok, reason, _ = wrapper.inspect_rime_runtime_bundle(bad_dir)
    harness.check(not ok and "校验失败" in reason, "篡改运行库被拒绝")

    bad_manifest_dir = make_runtime_bundle(base, "bundle-bad-manifest")
    write_text(os.path.join(bad_manifest_dir, "manifest.json"), "{")
    ok, reason, _ = wrapper.inspect_rime_runtime_bundle(bad_manifest_dir)
    harness.check(not ok and "有效 JSON" in reason, "损坏清单被拒绝")

    link_dir = make_runtime_bundle(base, "bundle-link")
    os.remove(os.path.join(link_dir, "fcitx-rime.so"))
    write_bytes(os.path.join(base, "outside.so"), b"fcitx-rime-bytes")
    os.symlink(os.path.join(base, "outside.so"), os.path.join(link_dir, "fcitx-rime.so"))
    ok, reason, _ = wrapper.inspect_rime_runtime_bundle(link_dir)
    harness.check(not ok and "符号链接" in reason, "随包目录内非 librime 软链被拒绝")

    # 部署：只写用户 XDG 目录，并生成标记；重复部署返回 current。
    fcitx_env = dict(env)
    fcitx_env["PATH"] = os.path.join(base, "bin")
    os.makedirs(fcitx_env["PATH"])
    write_text(os.path.join(fcitx_env["PATH"], "fcitx-remote"),
               "#!/bin/sh\necho 0\nexit 0\n", 0o755)
    harness.check(wrapper._fcitx4_rime_available(fcitx_env), "PATH 中 fcitx-remote 视为 fcitx4")
    status, detail = wrapper.deploy_rime_runtime(fcitx_env, resource_dir=bundle_dir)
    harness.eq(status, "deployed", "首次部署运行库：%s" % detail)
    lib_dir = os.path.join(env["XDG_CONFIG_HOME"], "fcitx", "lib")
    marker = os.path.join(env["XDG_DATA_HOME"], "t9linux", "rime-lua", "installed.json")
    harness.check(os.path.isfile(os.path.join(lib_dir, "fcitx-rime.so")), "写入 fcitx-rime.so")
    harness.check(os.path.isfile(os.path.join(lib_dir, "librime.so.1")), "写入 librime.so.1")
    harness.check(not os.path.islink(os.path.join(lib_dir, "librime.so.1")),
                  "用户目录 librime.so.1 是普通文件")
    harness.check(os.path.isfile(marker), "写入部署标记")
    harness.check(os.path.isfile(os.path.join(bundle_dir, "fcitx-rime.so")),
                  "随包目录不被修改")
    status, _ = wrapper.deploy_rime_runtime(fcitx_env, resource_dir=bundle_dir)
    harness.eq(status, "current", "重复部署返回 current")

    # 用户修改过的文件：拒绝覆盖。
    write_bytes(os.path.join(lib_dir, "fcitx-rime.so"), b"user-replaced")
    status, detail = wrapper.deploy_rime_runtime(fcitx_env, resource_dir=bundle_dir)
    harness.eq(status, "error", "未跟踪文件冲突返回 error")
    harness.check("拒绝覆盖" in detail, "冲突原因明确")
    with open(os.path.join(lib_dir, "fcitx-rime.so"), "rb") as stream:
        harness.eq(stream.read(), b"user-replaced", "冲突文件未被覆盖")

    # 目标符号链接：拒绝写入，链接目标不变。
    link_user = dict(fcitx_env)
    link_user["XDG_CONFIG_HOME"] = os.path.join(base, "link-config")
    link_user["XDG_DATA_HOME"] = os.path.join(base, "link-data")
    link_lib = os.path.join(link_user["XDG_CONFIG_HOME"], "fcitx", "lib")
    os.makedirs(link_lib)
    os.makedirs(link_user["XDG_DATA_HOME"])
    write_bytes(os.path.join(base, "link-outside.so"), b"outside")
    os.symlink(os.path.join(base, "link-outside.so"), os.path.join(link_lib, "fcitx-rime.so"))
    status, detail = wrapper.deploy_rime_runtime(link_user, resource_dir=bundle_dir)
    harness.eq(status, "error", "目标符号链接返回 error")
    harness.check("符号链接" in detail, "目标符号链接原因")
    with open(os.path.join(base, "link-outside.so"), "rb") as stream:
        harness.eq(stream.read(), b"outside", "符号链接目标未被修改")

    # 目录符号链接：拒绝写入。
    dir_user = dict(fcitx_env)
    dir_user["XDG_CONFIG_HOME"] = os.path.join(base, "dir-config")
    dir_user["XDG_DATA_HOME"] = os.path.join(base, "dir-data")
    os.makedirs(dir_user["XDG_CONFIG_HOME"])
    os.makedirs(dir_user["XDG_DATA_HOME"])
    os.makedirs(os.path.join(base, "real-fcitx"))
    os.symlink(os.path.join(base, "real-fcitx"),
               os.path.join(dir_user["XDG_CONFIG_HOME"], "fcitx"))
    status, detail = wrapper.deploy_rime_runtime(dir_user, resource_dir=bundle_dir)
    harness.eq(status, "error", "配置目录符号链接返回 error")
    harness.check("符号链接" in detail, "配置目录符号链接原因")
    harness.check(not os.path.exists(os.path.join(base, "real-fcitx", "lib")),
                  "配置目录符号链接未被写入")

    # 缺少随包目录：missing-resources。
    status, _ = wrapper.deploy_rime_runtime(fcitx_env, resource_dir="")
    harness.eq(status, "missing-resources", "缺少随包运行库")

    # 重启 fcitx4：运行中时执行 fcitx-remote -e 与 fcitx -d。
    restart_root = os.path.join(base, "restart")
    os.makedirs(os.path.join(restart_root, "bin"))
    restart_env = dict(fcitx_env)
    restart_env["XDG_CONFIG_HOME"] = os.path.join(restart_root, "config")
    restart_env["XDG_DATA_HOME"] = os.path.join(restart_root, "data")
    os.makedirs(restart_env["XDG_CONFIG_HOME"])
    os.makedirs(restart_env["XDG_DATA_HOME"])
    log = os.path.join(restart_root, "calls.log")
    state = os.path.join(restart_root, "state")
    write_text(state, "1")
    write_text(os.path.join(restart_root, "bin", "fcitx-remote"),
               "#!/bin/sh\n"
               "if [ \"$1\" = \"-e\" ]; then echo 0 > \"%s\"; echo remote-e >> \"%s\"; exit 0; fi\n"
               "/bin/cat \"%s\"\n" % (state, log, state), 0o755)
    write_text(os.path.join(restart_root, "bin", "fcitx"),
               "#!/bin/sh\necho fcitx:\"$*\" >> \"%s\"\nexit 0\n" % log, 0o755)
    restart_env["PATH"] = os.path.join(restart_root, "bin") + ":/usr/bin:/bin"
    restart_env["T9_RIME_RUNTIME_DIR"] = bundle_dir
    status = wrapper.ensure_rime_runtime_for_launch(restart_env)
    harness.eq(status, "deployed", "ensure 部署运行库")
    with open(log, "r", encoding="utf-8") as stream:
        calls = stream.read()
    harness.contains(calls, "remote-e", "运行库部署后退出旧 fcitx4")
    harness.contains(calls, "fcitx:-d", "运行库部署后重启 fcitx4")

    # 部署失败：明确告警但不抛异常。
    bad_user = dict(fcitx_env)
    bad_user["T9_RIME_RUNTIME_DIR"] = bundle_dir
    bad_user["XDG_CONFIG_HOME"] = os.path.join(base, "bad-config")
    bad_user["XDG_DATA_HOME"] = os.path.join(base, "bad-data")
    os.makedirs(os.path.join(bad_user["XDG_CONFIG_HOME"], "fcitx"))
    os.makedirs(bad_user["XDG_DATA_HOME"])
    write_text(os.path.join(bad_user["XDG_CONFIG_HOME"], "fcitx", "lib"), "not-a-dir")
    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        status = wrapper.ensure_rime_runtime_for_launch(bad_user)
    harness.eq(status, "error", "非法目标目录返回 error")
    harness.contains(stderr.getvalue(), "无法自动部署随包 Rime Lua 运行库", "部署失败告警")


def test_runtime_e2e(harness, wrapper, wrapper_path, root):
    fixture = make_fixture(root, wrapper, "runtime-e2e")
    bundle_dir = make_runtime_bundle(fixture["base"], "rime-lua-bundle")
    fixture["env"]["T9_RIME_RUNTIME_DIR"] = bundle_dir
    fixture["env"]["T9_RIME_SYSTEM_ROOT"] = os.path.join(fixture["base"], "empty-root")
    os.makedirs(fixture["env"]["T9_RIME_SYSTEM_ROOT"])
    state = os.path.join(fixture["base"], "fcitx-state")
    write_text(state, "1")
    write_text(os.path.join(fixture["dirs"]["bin"], "fcitx-remote"),
               "#!/bin/sh\n"
               "if [ \"$1\" = \"-e\" ]; then echo 0 > \"%s\"; echo remote-e >> \"$T9_TEST_MARKER\"; exit 0; fi\n"
               "/bin/cat \"%s\"\n" % (state, state), 0o755)
    write_text(os.path.join(fixture["dirs"]["bin"], "fcitx"),
               "#!/bin/sh\necho fcitx:\"$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n", 0o755)
    result = run_wrapper(wrapper_path, fixture, ["--layout", "xiaobai-t9", "--size", "380x413"])
    harness.eq(result.returncode, 0, "运行库端到端退出码")
    harness.eq(result.stderr, "", "运行库端到端无告警")
    lib_dir = os.path.join(fixture["dirs"]["xdg_config"], "fcitx", "lib")
    harness.check(os.path.isfile(os.path.join(lib_dir, "fcitx-rime.so")),
                  "未运行 installer 也部署 fcitx-rime.so")
    harness.check(os.path.isfile(os.path.join(lib_dir, "librime.so.1.4.0")),
                  "未运行 installer 也部署 librime.so.1.4.0")
    harness.check(os.path.isfile(os.path.join(
        fixture["dirs"]["xdg_data"], "t9linux", "rime-lua", "installed.json")),
        "写入运行库部署标记")
    text = marker_text(fixture)
    harness.contains(text, "remote-e", "部署后重启 fcitx4")
    harness.contains(text, "fcitx:-d", "部署后启动 fcitx -d")
    harness.contains(text, "fallback:--layout xiaobai-t9 --size 380x413",
                     "运行库部署后仍正常启动 onboard")
    harness.check(not os.path.exists(os.path.join(bundle_dir, "installed.json")),
                  "不向随包目录写入标记")

    # 随包运行库损坏：告警并继续启动软键盘。
    bad_fixture = make_fixture(root, wrapper, "runtime-e2e-bad")
    bad_bundle = make_runtime_bundle(bad_fixture["base"], "rime-lua-bundle")
    write_bytes(os.path.join(bad_bundle, "librime.so.1.4.0"), b"broken")
    bad_fixture["env"]["T9_RIME_RUNTIME_DIR"] = bad_bundle
    bad_fixture["env"]["T9_RIME_SYSTEM_ROOT"] = os.path.join(bad_fixture["base"], "empty-root")
    os.makedirs(bad_fixture["env"]["T9_RIME_SYSTEM_ROOT"])
    write_text(os.path.join(bad_fixture["dirs"]["bin"], "fcitx-remote"),
               "#!/bin/sh\necho 0\n", 0o755)
    result = run_wrapper(wrapper_path, bad_fixture, ["--layout", "xiaobai-t9"])
    harness.eq(result.returncode, 0, "损坏运行库退出码")
    harness.contains(result.stderr, "无法自动部署随包 Rime Lua 运行库", "损坏运行库告警")
    harness.check(not os.path.exists(os.path.join(
        bad_fixture["dirs"]["xdg_config"], "fcitx", "lib", "fcitx-rime.so")),
        "损坏运行库不写入用户目录")
    harness.contains(marker_text(bad_fixture), "fallback:--layout xiaobai-t9",
                     "损坏运行库仍启动 onboard")


# ---------------------------------------------------------------------------
# 端到端测试：真实运行包装器子进程，使用假 onboard/Onboard 夹具
# ---------------------------------------------------------------------------

def make_fixture(root, wrapper, name, with_gtk_mode=None, with_background=None):
    base = os.path.join(root, name)
    shutil.rmtree(base, ignore_errors=True)
    dirs = {key: os.path.join(base, key) for key in (
        "home", "xdg_config", "xdg_data", "xdg_cache", "runtime", "bin", "marker", "tmp",
        "resources", "sysroot")}
    for key, path in dirs.items():
        os.makedirs(path)
    os.chmod(dirs["runtime"], 0o700)
    dirs["marker"] = os.path.join(base, "marker.txt")
    write_text(dirs["marker"], "")
    write_resources(dirs["resources"])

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
        "PATH": dirs["bin"],
        "T9_RIME_SYSTEM_ROOT": dirs["sysroot"],
        "PYTHONPATH": pkg,
        "PYTHONDONTWRITEBYTECODE": "1",
        "LANG": "C.UTF-8",
        "LC_ALL": "C.UTF-8",
        "TMPDIR": dirs["tmp"],
        "T9_TEST_MARKER": dirs["marker"],
        "T9_ONBOARD_RESOURCES_DIR": dirs["resources"],
    }
    if with_gtk_mode:
        env["T9_TEST_GTK_MODE"] = with_gtk_mode
    background = os.path.join(dirs["xdg_config"], "t9linux", "onboard-background.png")
    if with_background is not None:
        os.makedirs(os.path.dirname(background), exist_ok=True)
        write_bytes(background, with_background)
    return {"base": base, "dirs": dirs, "env": env, "background": background,
            "marker": dirs["marker"], "resources": dirs["resources"]}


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
    xdg_data = os.path.join(base, "xdg_data")
    sysroot = os.path.join(base, "sysroot")
    os.makedirs(self_dir)
    os.makedirs(real_dir)
    os.makedirs(cfg)
    os.makedirs(xdg_data)
    os.makedirs(sysroot)
    write_resources(os.path.join(base, "share", "t9linux", "onboard"))
    self_copy = os.path.join(self_dir, "t9-onboard")
    shutil.copyfile(wrapper_path, self_copy)
    os.chmod(self_copy, 0o755)
    os.symlink("t9-onboard", os.path.join(self_dir, "onboard"))
    marker = os.path.join(base, "marker.txt")
    write_text(marker, "")
    write_text(os.path.join(real_dir, "onboard"),
               "#!/bin/sh\nprintf 'real:%s\\n' \"$*\" >> \"$T9_TEST_MARKER\"\nexit 0\n", 0o755)
    env = dict(os.environ)
    env.pop("T9_ONBOARD_RESOURCES_DIR", None)
    env.pop("T9_RIME_RUNTIME_DIR", None)
    env.pop("T9_RIME_SYSTEM_ROOT", None)
    env.update({
        "HOME": base,
        "XDG_CONFIG_HOME": cfg,
        "XDG_DATA_HOME": xdg_data,
        "XDG_DATA_DIRS": "/usr/share",
        "PATH": self_dir + os.pathsep + real_dir,
        "T9_RIME_SYSTEM_ROOT": sysroot,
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
    deployed_layout = os.path.join(xdg_data, "onboard", "layouts", "xiaobai-t9.onboard")
    harness.check(os.path.isfile(deployed_layout), "自身跳过路径按安装树相对位置部署布局")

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



def test_layout_helpers(harness, wrapper):
    harness.eq(wrapper._data_home({"HOME": "/home/u"}), "/home/u/.local/share",
               "数据目录 HOME 回退")
    harness.eq(wrapper._data_home({"HOME": "/home/u", "XDG_DATA_HOME": "/x/y/"}),
               "/x/y", "绝对 XDG_DATA_HOME")
    harness.eq(wrapper._data_home({"HOME": "/home/u", "XDG_DATA_HOME": "rel"}),
               "/home/u/.local/share", "相对 XDG_DATA_HOME 回退")
    harness.eq(wrapper._data_home({}), "", "无 HOME 数据目录为空")
    harness.eq(wrapper._data_home({"HOME": "/"}), "", "根 HOME 数据目录为空")

    harness.eq(wrapper._data_dirs({}), ["/usr/local/share", "/usr/share"], "默认数据目录")
    harness.eq(wrapper._data_dirs({"XDG_DATA_DIRS": "/a/:/b:rel:"}), ["/a", "/b"],
               "显式数据目录过滤相对路径")
    harness.eq(wrapper._data_dirs({"XDG_DATA_DIRS": ":"}), [], "空数据目录项")

    harness.eq(wrapper.resolve_onboard_resources_dir(
        {"T9_ONBOARD_RESOURCES_DIR": "/opt/x/onboard/"}, "/opt/x/bin/t9-onboard"),
        "/opt/x/onboard", "显式资源目录")
    harness.eq(wrapper.resolve_onboard_resources_dir({}, "/opt/x/bin/t9-onboard"),
               "/opt/x/share/t9linux/onboard", "安装树相对路径")
    harness.eq(wrapper.resolve_onboard_resources_dir({}, "/opt/x/bin/../bin/t9-onboard"),
               "/opt/x/share/t9linux/onboard", "包装器路径规范化")

    harness.eq(wrapper.requested_layout(["--layout", "xiaobai-t9", "--size", "380x413"]),
               "xiaobai-t9", "--layout 值")
    harness.eq(wrapper.requested_layout(["--layout=xiaobai-t9"]), "xiaobai-t9",
               "--layout= 形式")
    harness.eq(wrapper.requested_layout(["-l", "xiaobai-t9"]), "xiaobai-t9", "-l 值")
    harness.eq(wrapper.requested_layout(["-lxiaobai-t9"]), "xiaobai-t9", "-l 紧贴值")
    harness.eq(wrapper.requested_layout(["-l", "Phone", "--layout", "xiaobai-t9"]),
               "xiaobai-t9", "后者覆盖")
    harness.eq(wrapper.requested_layout(["--", "-l", "xiaobai-t9"]), None,
               "-- 之后不解析")
    harness.eq(wrapper.requested_layout([]), None, "无布局参数")

    harness.check(wrapper._validate_layout_data(FIXTURE_LAYOUT) is None, "合法布局数据")
    harness.contains(wrapper._validate_layout_data(b'<keyboard id="other"/>'), "不是有效",
                     "布局 id 校验")
    harness.check(wrapper._validate_svg_data(FIXTURE_SVG) is None, "合法 SVG 数据")
    harness.contains(wrapper._validate_svg_data(b"<html/>"), "不是有效", "SVG 校验")


def test_layout_deploy(harness, wrapper, root):
    res = write_resources(os.path.join(root, "layout-res", "resources"))

    # 1) 全新用户目录：部署两个文件，无临时文件残留；内容一致时幂等不重写。
    data = os.path.join(root, "layout-ok", "xdg_data")
    env = {"HOME": os.path.join(root, "layout-ok", "home"), "XDG_DATA_HOME": data,
           "XDG_DATA_DIRS": "/usr/local/share:/usr/share"}
    status, reason = wrapper.deploy_t9_layout(env, resource_dir=res)
    harness.eq((status, reason), ("deployed", ""), "首次部署成功")
    layouts = os.path.join(data, "onboard", "layouts")
    layout_path = os.path.join(layouts, "xiaobai-t9.onboard")
    svg_path = os.path.join(layouts, "xiaobai-t9.svg")
    with open(layout_path, "rb") as stream:
        harness.eq(stream.read(), FIXTURE_LAYOUT, "部署布局内容")
    with open(svg_path, "rb") as stream:
        harness.eq(stream.read(), FIXTURE_SVG, "部署 SVG 内容")
    harness.eq(sorted(os.listdir(layouts)), ["xiaobai-t9.onboard", "xiaobai-t9.svg"],
               "无临时文件残留")
    harness.check(not os.path.islink(layout_path) and not os.path.islink(svg_path),
                  "部署结果为常规文件")
    before_layout = os.stat(layout_path)
    before_svg = os.stat(svg_path)
    status, reason = wrapper.deploy_t9_layout(env, resource_dir=res)
    harness.eq((status, reason), ("current", ""), "内容一致返回 current")
    after_layout = os.stat(layout_path)
    after_svg = os.stat(svg_path)
    harness.check(before_layout.st_ino == after_layout.st_ino
                  and before_layout.st_mtime_ns == after_layout.st_mtime_ns,
                  "布局文件未被重写")
    harness.check(before_svg.st_ino == after_svg.st_ino
                  and before_svg.st_mtime_ns == after_svg.st_mtime_ns, "SVG 文件未被重写")

    # 2) 内容变更：仅替换变化的文件，且通过同目录临时文件 os.replace 原子替换。
    old_layout = (b'<keyboard id="xiaobai-t9" format="3.2">'
                  b'<panel filename="xiaobai-t9.svg"/></keyboard>\n')
    write_bytes(layout_path, old_layout)
    replace_calls = []
    original_replace = os.replace

    def spy_replace(src, dst):
        replace_calls.append((src, dst, os.path.exists(dst)))
        return original_replace(src, dst)

    os.replace = spy_replace
    try:
        status, reason = wrapper.deploy_t9_layout(env, resource_dir=res)
    finally:
        os.replace = original_replace
    harness.eq((status, reason), ("deployed", ""), "内容变更后重新部署")
    harness.eq(len(replace_calls), 1, "仅替换变化的布局文件")
    if replace_calls:
        src, dst, existed = replace_calls[0]
        harness.eq(dst, layout_path, "替换目标为布局文件")
        harness.eq(os.path.dirname(src), layouts, "临时文件与目标同目录")
        harness.check(existed, "替换前旧目标仍存在（原子替换）")
        harness.check(os.path.basename(src).startswith(".") and ".tmp-" in src,
                      "临时文件名带 tmp 标记")
    with open(layout_path, "rb") as stream:
        harness.eq(stream.read(), FIXTURE_LAYOUT, "布局已更新")
    harness.eq(os.stat(svg_path).st_ino, before_svg.st_ino, "未变化的 SVG 不重写")

    # 3) 已有合法用户布局但资源目录缺失：保留现有文件，返回 current。
    status, reason = wrapper.deploy_t9_layout(
        env, resource_dir=os.path.join(root, "no-such-res"))
    harness.eq((status, reason), ("current", ""), "资源缺失但用户布局可用")
    with open(layout_path, "rb") as stream:
        harness.eq(stream.read(), FIXTURE_LAYOUT, "现有布局保持不变")

    # 4) 缺失资源且用户布局缺失：返回 missing-resources，不创建用户目录。
    data2 = os.path.join(root, "layout-missing", "xdg_data")
    env2 = {"HOME": os.path.join(root, "layout-missing", "home"), "XDG_DATA_HOME": data2}
    status, reason = wrapper.deploy_t9_layout(
        env2, resource_dir=os.path.join(root, "no-such-res"))
    harness.eq(status, "missing-resources", "资源目录缺失状态")
    harness.contains(reason, "未找到已安装的 xiaobai-t9 布局资源目录", "资源目录缺失原因")
    harness.check(not os.path.exists(os.path.join(data2, "onboard")), "失败时不创建用户目录")

    # 5) 目标文件是符号链接：拒绝、不写其他文件、链接目标不变。
    data3 = os.path.join(root, "layout-symlink", "xdg_data")
    layouts3 = os.path.join(data3, "onboard", "layouts")
    os.makedirs(layouts3)
    outside = os.path.join(root, "layout-symlink", "outside.onboard")
    write_bytes(outside, b"outside")
    os.symlink(outside, os.path.join(layouts3, "xiaobai-t9.onboard"))
    env3 = {"HOME": os.path.join(root, "layout-symlink", "home"), "XDG_DATA_HOME": data3}
    status, reason = wrapper.deploy_t9_layout(env3, resource_dir=res)
    harness.eq(status, "error", "符号链接目标被拒绝")
    harness.contains(reason, "符号链接", "符号链接目标原因")
    with open(outside, "rb") as stream:
        harness.eq(stream.read(), b"outside", "符号链接指向文件未被修改")
    harness.check(os.path.islink(os.path.join(layouts3, "xiaobai-t9.onboard")),
                  "符号链接保持原样")
    harness.check(not os.path.exists(os.path.join(layouts3, "xiaobai-t9.svg")),
                  "拒绝时不写入其他文件")

    # 6) 目录符号链接：拒绝且不通过链接目录写入。
    data4 = os.path.join(root, "layout-dirsymlink", "xdg_data")
    real_layouts = os.path.join(root, "layout-dirsymlink", "real")
    os.makedirs(os.path.join(data4, "onboard"))
    os.makedirs(real_layouts)
    os.symlink(real_layouts, os.path.join(data4, "onboard", "layouts"))
    env4 = {"HOME": os.path.join(root, "layout-dirsymlink", "home"), "XDG_DATA_HOME": data4}
    status, reason = wrapper.deploy_t9_layout(env4, resource_dir=res)
    harness.eq(status, "error", "布局目录符号链接被拒绝")
    harness.contains(reason, "符号链接", "布局目录符号链接原因")
    harness.eq(os.listdir(real_layouts), [], "不通过符号链接目录写入")

    # 7) 数据目录异常、HOME 缺失、与系统布局目录重叠。
    data5 = os.path.join(root, "layout-file", "xdg_data")
    write_bytes(data5, b"not a dir")
    env5 = {"HOME": os.path.join(root, "layout-file", "home"), "XDG_DATA_HOME": data5}
    status, reason = wrapper.deploy_t9_layout(env5, resource_dir=res)
    harness.eq(status, "error", "数据目录不是目录")
    harness.contains(reason, "不是目录", "数据目录不是目录原因")

    status, reason = wrapper.deploy_t9_layout({"HOME": "/"}, resource_dir=res)
    harness.eq(status, "error", "缺少 HOME/XDG 数据目录")
    harness.contains(reason, "无法确定用户数据目录", "缺少 HOME/XDG 原因")

    sysroot = os.path.join(root, "layout-overlap", "sys")
    sys_share = os.path.join(sysroot, "share")
    os.makedirs(sys_share)
    env6 = {"HOME": os.path.join(sysroot, "home"), "XDG_DATA_HOME": sys_share,
            "XDG_DATA_DIRS": sys_share}
    status, reason = wrapper.deploy_t9_layout(env6, resource_dir=res)
    harness.eq(status, "error", "系统布局目录重叠被拒绝")
    harness.contains(reason, "重叠", "重叠原因")
    harness.check(not os.path.exists(os.path.join(sys_share, "onboard")),
                  "系统目录未被写入")

    # 8) 资源目录位于用户布局目录内、相对路径、资源符号链接、无效内容、缺少 SVG。
    data7 = os.path.join(root, "layout-inside", "xdg_data")
    inside_res = write_resources(os.path.join(data7, "onboard", "layouts", "res"))
    env7 = {"HOME": os.path.join(root, "layout-inside", "home"), "XDG_DATA_HOME": data7}
    status, reason = wrapper.deploy_t9_layout(env7, resource_dir=inside_res)
    harness.eq(status, "error", "资源目录位于用户布局目录内被拒绝")
    harness.contains(reason, "位于用户布局目录内", "资源目录位置原因")

    status, reason = wrapper.deploy_t9_layout(env7, resource_dir="relative/resources")
    harness.eq(status, "error", "相对资源目录被拒绝")
    harness.contains(reason, "绝对路径", "相对资源目录原因")

    res_sym = write_resources(os.path.join(root, "layout-badsrc", "res"))
    os.unlink(os.path.join(res_sym, "xiaobai-t9.onboard"))
    src_outside = os.path.join(root, "layout-badsrc", "outside.onboard")
    write_bytes(src_outside, FIXTURE_LAYOUT)
    os.symlink(src_outside, os.path.join(res_sym, "xiaobai-t9.onboard"))
    data8 = os.path.join(root, "layout-badsrc", "xdg_data")
    env8 = {"HOME": os.path.join(root, "layout-badsrc", "home"), "XDG_DATA_HOME": data8}
    status, reason = wrapper.deploy_t9_layout(env8, resource_dir=res_sym)
    harness.eq(status, "error", "资源符号链接被拒绝")
    harness.contains(reason, "符号链接", "资源符号链接原因")
    harness.check(not os.path.exists(os.path.join(data8, "onboard")),
                  "资源无效时不写入")

    res_bad = write_resources(os.path.join(root, "layout-badcontent", "res"),
                              layout=b"<html>not a layout</html>")
    status, reason = wrapper.deploy_t9_layout(env8, resource_dir=res_bad)
    harness.eq(status, "error", "无效布局资源被拒绝")
    harness.contains(reason, "不是有效的 xiaobai-t9 Onboard 布局文件",
                     "无效布局资源原因")

    res_nosvg = write_resources(os.path.join(root, "layout-nosvg", "res"), svg=None)
    status, reason = wrapper.deploy_t9_layout(env8, resource_dir=res_nosvg)
    harness.eq(status, "missing-resources", "缺少 SVG 资源")
    harness.contains(reason, "缺少文件", "缺少 SVG 原因")

    # 9) 原子替换失败：返回错误且清理临时文件。
    data9 = os.path.join(root, "layout-writefail", "xdg_data")
    env9 = {"HOME": os.path.join(root, "layout-writefail", "home"), "XDG_DATA_HOME": data9}

    def failing_replace(src, dst):
        raise OSError("simulated replace failure")

    os.replace = failing_replace
    try:
        status, reason = wrapper.deploy_t9_layout(env9, resource_dir=res)
    finally:
        os.replace = original_replace
    harness.eq(status, "error", "原子替换失败状态")
    harness.contains(reason, "无法写入", "原子替换失败原因")
    harness.eq(os.listdir(os.path.join(data9, "onboard", "layouts")), [],
               "替换失败后清理临时文件")


def test_layout_launch(harness, wrapper, root):
    data = os.path.join(root, "launch-missing", "xdg_data")
    env = {"HOME": os.path.join(root, "launch-missing", "home"), "XDG_DATA_HOME": data}
    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        status = wrapper.ensure_layout_for_launch(
            ["--layout", "xiaobai-t9"], env, "/opt/x/bin/t9-onboard")
    harness.eq(status, "missing-resources", "显式 T9 布局缺资源状态")
    harness.contains(stderr.getvalue(), "未找到已安装的 xiaobai-t9 软键盘布局资源",
                     "显式 T9 布局缺资源告警")
    harness.contains(stderr.getvalue(), "回退到系统默认布局", "回退提示")
    harness.check(not os.path.exists(os.path.join(data, "onboard")),
                  "缺资源时不创建用户目录")

    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        status = wrapper.ensure_layout_for_launch(
            ["--layout", "Phone"], env, "/opt/x/bin/t9-onboard")
    harness.eq(status, None, "非 T9 布局跳过部署")
    harness.eq(stderr.getvalue(), "", "非 T9 布局不告警")

    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        status = wrapper.ensure_layout_for_launch([], env, "/opt/x/bin/t9-onboard")
    harness.eq(status, "missing-resources", "无布局参数缺资源状态")
    harness.eq(stderr.getvalue(), "", "无布局参数缺资源不告警")

    data_s = os.path.join(root, "launch-symlink", "xdg_data")
    layouts_s = os.path.join(data_s, "onboard", "layouts")
    os.makedirs(layouts_s)
    outside = os.path.join(root, "launch-symlink", "outside.onboard")
    write_bytes(outside, b"outside")
    os.symlink(outside, os.path.join(layouts_s, "xiaobai-t9.onboard"))
    env_s = {"HOME": os.path.join(root, "launch-symlink", "home"),
             "XDG_DATA_HOME": data_s}
    stderr = io.StringIO()
    with contextlib.redirect_stderr(stderr):
        status = wrapper.ensure_layout_for_launch(
            ["--layout", "xiaobai-t9"], env_s, "/opt/x/bin/t9-onboard")
    harness.eq(status, "error", "符号链接目标告警状态")
    harness.contains(stderr.getvalue(), "无法自动部署 xiaobai-t9 软键盘布局", "部署失败告警")
    harness.contains(stderr.getvalue(), "符号链接", "部署失败原因")
    with open(outside, "rb") as stream:
        harness.eq(stream.read(), b"outside", "回退时符号链接目标未被修改")


def test_wrapper_layout_e2e(harness, wrapper, wrapper_path, root):
    args = ["--layout", "xiaobai-t9", "--size", "380x413"]
    repo_resources = os.path.normpath(
        os.path.join(os.path.dirname(wrapper_path), "..", "resources", "onboard"))
    has_repo_resources = all(
        os.path.isfile(os.path.join(repo_resources, name))
        for name in ("xiaobai-t9.onboard", "xiaobai-t9.svg"))

    # 1) 未运行 installer：仅凭安装树 app/bin + app/share/t9linux/onboard 自动部署。
    installed = os.path.join(root, "layout-e2e-installed")
    shutil.rmtree(installed, ignore_errors=True)
    app_bin = os.path.join(installed, "app", "bin")
    app_share = os.path.join(installed, "app", "share", "t9linux", "onboard")
    os.makedirs(app_bin)
    installed_wrapper = os.path.join(app_bin, "t9-onboard")
    shutil.copyfile(wrapper_path, installed_wrapper)
    os.chmod(installed_wrapper, 0o755)
    if has_repo_resources:
        os.makedirs(app_share)
        for name in ("xiaobai-t9.onboard", "xiaobai-t9.svg"):
            shutil.copyfile(os.path.join(repo_resources, name),
                            os.path.join(app_share, name))
    else:
        write_resources(app_share)
    fixture = make_fixture(root, wrapper, "layout-e2e-installed-run")
    env = dict(fixture["env"])
    env.pop("T9_ONBOARD_RESOURCES_DIR", None)
    env["XDG_DATA_DIRS"] = "/usr/share"
    result = subprocess.run([installed_wrapper] + args, env=env, cwd=installed,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                            timeout=15)
    harness.eq(result.returncode, 0, "安装树启动退出码")
    harness.eq(result.stderr, "", "安装树启动无警告")
    harness.eq(marker_text(fixture), "fallback:--layout xiaobai-t9 --size 380x413\n",
               "安装树启动透传参数")
    layouts = os.path.join(fixture["dirs"]["xdg_data"], "onboard", "layouts")
    for name in ("xiaobai-t9.onboard", "xiaobai-t9.svg"):
        deployed = os.path.join(layouts, name)
        harness.check(os.path.isfile(deployed) and not os.path.islink(deployed),
                      "安装树自动部署 " + name)
        with open(os.path.join(app_share, name), "rb") as src, \
                open(deployed, "rb") as dst:
            harness.eq(dst.read(), src.read(), "部署内容与安装资源一致：" + name)
    if has_repo_resources:
        with open(os.path.join(layouts, "xiaobai-t9.onboard"), "rb") as stream:
            harness.contains(stream.read(), b'<key id="move"', "部署布局包含移动按钮")
        with open(os.path.join(layouts, "xiaobai-t9.svg"), "rb") as stream:
            harness.contains(stream.read(), b'id="key-move"', "部署 SVG 包含移动键几何")

    # 2) 无 --layout 参数也部署 T9 布局。
    fixture = make_fixture(root, wrapper, "layout-e2e-default")
    result = run_wrapper(wrapper_path, fixture, ["--size", "380x413"])
    harness.eq(result.returncode, 0, "无布局参数退出码")
    harness.eq(result.stderr, "", "无布局参数无警告")
    harness.check(os.path.isfile(os.path.join(
        fixture["dirs"]["xdg_data"], "onboard", "layouts", "xiaobai-t9.onboard")),
        "无布局参数也部署 T9 布局")

    # 3) 显式 T9 布局但资源缺失：明确告警、不写用户目录、仍启动系统 onboard。
    fixture = make_fixture(root, wrapper, "layout-e2e-missing")
    fixture["env"]["T9_ONBOARD_RESOURCES_DIR"] = os.path.join(
        root, "layout-e2e-missing", "absent")
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "缺资源退出码")
    harness.contains(result.stderr, "未找到已安装的 xiaobai-t9 软键盘布局资源", "缺资源告警")
    harness.contains(result.stderr, "回退到系统默认布局", "缺资源回退提示")
    harness.eq(marker_text(fixture), "fallback:--layout xiaobai-t9 --size 380x413\n",
               "缺资源仍启动系统 onboard")
    harness.check(not os.path.exists(os.path.join(fixture["dirs"]["xdg_data"], "onboard")),
                  "缺资源不写用户目录")

    # 4) 目标符号链接：告警、不覆盖链接目标、仍启动系统 onboard。
    fixture = make_fixture(root, wrapper, "layout-e2e-symlink")
    layouts = os.path.join(fixture["dirs"]["xdg_data"], "onboard", "layouts")
    os.makedirs(layouts)
    outside = os.path.join(fixture["base"], "outside.onboard")
    write_bytes(outside, b"outside")
    os.symlink(outside, os.path.join(layouts, "xiaobai-t9.onboard"))
    result = run_wrapper(wrapper_path, fixture, args)
    harness.eq(result.returncode, 0, "符号链接布局退出码")
    harness.contains(result.stderr, "无法自动部署 xiaobai-t9 软键盘布局", "符号链接布局告警")
    harness.contains(result.stderr, "符号链接", "符号链接布局原因")
    harness.check(os.path.islink(os.path.join(layouts, "xiaobai-t9.onboard")),
                  "符号链接未被替换")
    with open(outside, "rb") as stream:
        harness.eq(stream.read(), b"outside", "符号链接目标未被修改")
    harness.eq(marker_text(fixture), "fallback:--layout xiaobai-t9 --size 380x413\n",
               "符号链接布局仍启动系统 onboard")

    # 5) 非 T9 布局：不部署也不告警。
    fixture = make_fixture(root, wrapper, "layout-e2e-other")
    fixture["env"]["T9_ONBOARD_RESOURCES_DIR"] = os.path.join(
        root, "layout-e2e-other", "absent")
    result = run_wrapper(wrapper_path, fixture, ["--layout", "Phone", "--size", "380x413"])
    harness.eq(result.returncode, 0, "非 T9 布局退出码")
    harness.eq(result.stderr, "", "非 T9 布局无警告")
    harness.check(not os.path.exists(os.path.join(fixture["dirs"]["xdg_data"], "onboard")),
                  "非 T9 布局不部署")

    # 6) --layout=xiaobai-t9 形式同样触发部署。
    fixture = make_fixture(root, wrapper, "layout-e2e-equals")
    result = run_wrapper(wrapper_path, fixture, ["--layout=xiaobai-t9"])
    harness.eq(result.returncode, 0, "--layout= 退出码")
    harness.eq(result.stderr, "", "--layout= 无警告")
    harness.check(os.path.isfile(os.path.join(
        fixture["dirs"]["xdg_data"], "onboard", "layouts", "xiaobai-t9.onboard")),
        "--layout= 也部署 T9 布局")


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
    test_layout_helpers(harness, wrapper)
    test_layout_deploy(harness, wrapper, root)
    test_layout_launch(harness, wrapper, root)
    test_runtime_helpers(harness, wrapper, root)
    test_wrapper_e2e(harness, wrapper, wrapper_path, root)
    test_wrapper_layout_e2e(harness, wrapper, wrapper_path, root)
    test_runtime_e2e(harness, wrapper, wrapper_path, root)
    print("tst_onboard_wrapper: %d checks, %d failures" % (harness.checks, harness.failures))
    return 0 if harness.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
