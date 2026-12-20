"""desktop.py 1.2.1 | Exercise a clean, disposable Windows CI desktop only.

Never replace user settings. Simulate 15 autostart profiles and measure only
the manager after startup. This is a smoke test, not a Windows 8.1 benchmark.
"""
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import sys
import time

assert os.environ.get("GITHUB_ACTIONS") == "true"
folder = Path("build")
config = folder / "config.toml"
assert not config.exists() and not (folder / "session.lock").exists()
folder.mkdir(exist_ok=True)
user = c.WinDLL("user32")
kernel = c.WinDLL("kernel32")
send = user.SendMessageW
send.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
send.restype = c.c_ssize_t
user.FindWindowW.restype = user.GetDlgItem.restype = w.HWND
user.GetDlgItem.argtypes = [w.HWND, c.c_int]


def wait(check, desc):
    for _ in range(240):
        if check():
            return
        time.sleep(0.05)
    raise RuntimeError(desc)


def control(number):
    return user.GetDlgItem(window, number)


def text(number):
    buf = c.create_unicode_buffer(65536)
    send(control(number), 13, len(buf), c.addressof(buf))
    return buf.value


def click(number):
    send(window, 273, number, control(number))


def line(message):
    buf = c.create_unicode_buffer(message)
    send(control(121), 12, 0, c.addressof(buf))
    click(108)


def snapshot(hwnd, name):
    # Only capture the synthetic application's own client, never the desktop.
    import struct
    gdi = c.WinDLL("gdi32")
    hwnd = w.HWND(hwnd)
    r = w.RECT()
    user.GetClientRect(hwnd, c.byref(r))
    width, height = r.right, r.bottom
    user.GetDC.restype = gdi.CreateCompatibleDC.restype = gdi.CreateCompatibleBitmap.restype = gdi.SelectObject.restype = c.c_void_p
    dc = w.HDC(user.GetDC(hwnd))
    mem = w.HDC(gdi.CreateCompatibleDC(dc))
    bmp = w.HBITMAP(gdi.CreateCompatibleBitmap(dc, width, height))
    old = c.c_void_p(gdi.SelectObject(mem, bmp))
    user.PrintWindow(hwnd, mem, 1)
    gdi.SelectObject(mem, old)
    data = c.create_string_buffer(width * height * 4)
    header = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 32, 0, len(data), 0, 0, 0, 0)
    assert gdi.GetDIBits(mem, bmp, 0, height, data, c.create_string_buffer(header), 0)
    Path(name + ".bmp").write_bytes(struct.pack("<2sIII", b"BM", 54 + len(data), 0, 54) + header + data.raw)
    gdi.DeleteObject(bmp)
    gdi.DeleteDC(mem)
    user.ReleaseDC(hwnd, dc)


def sample():
    values = subprocess.check_output(
        ["powershell.exe", "-NoProfile", "-Command",
         f"$p = Get-Process -Id {app.pid}; "
         "@($p.CPU, $p.WorkingSet64, $p.PrivateMemorySize64) | ConvertTo-Json -Compress"],
        text=True)
    return json.loads(values)


profiles = ["[manager]", "startup_delay_ms = 25", "[defaults]", "history_kib = 128"]
for i in range(15):
    args = "colors" if i == 0 else "keys" if i == 1 else "retry" if i == 2 else "flood" if i == 3 else ""
    fields = dict(name=f"Test {i}", path=str(Path(__file__).with_name("probe.py").resolve()),
                  arguments=args, interpreter=sys.executable, stop_command="q" if i == 1 else "quit",
                  input="key" if i == 1 else "line", display="dashboard" if i == 1 else "log",
                  restart_on_failure=i == 2)
    profiles.append("[[scripts]]")
    profiles.extend(f"{k} = {json.dumps(v, ensure_ascii=False)}" for k, v in fields.items())
with config.open("x", encoding="utf-8") as file:
    file.write("\n".join(profiles))
app = subprocess.Popen([r"build\ScriptConsoleManager.exe"])
try:
    wait(lambda: user.FindWindowW("SVM.Main", None), "window")
    window = user.FindWindowW("SVM.Main", None)
    wait(lambda: "Orange" in text(120), "autostart and ANSI view")
    assert "äöü" in text(120)
    line("hello")
    wait(lambda: "ECHO hello" in text(120), "line input")
    click(501)
    wait(lambda: "Press M" in text(120), "second tab")
    user.PostMessageW(w.HWND(control(120)), 258, ord("h"), 0)
    wait(lambda: "KEY 68" in text(120), "focused hotkeys")
    assert "Orange" not in text(120)
    click(502)
    wait(lambda: "RECOVERED" in text(120), "automatic restart")
    click(503)
    wait(lambda: "Line 24999 " in text(120), "large burst")
    assert "Line 100 " not in text(120)
    click(500)
    assert "ECHO hello" in text(120) and "KEY 68" not in text(120)
    assert "Private" in text(112) and "PID " not in text(112), text(112)
    click(105)
    settings = user.FindWindowW("SVM.Settings", None)
    send(settings, 273, 248, 0)
    send(settings, 273, 1, 0)
    before = text(112).split("PID ")[1].split()[0]
    click(102)
    wait(lambda: "PID " in text(112) and text(112).split("PID ")[1].split()[0] != before
         and "GREEN" in text(120), "graceful restart")
    click(105)
    wait(lambda: user.FindWindowW("SVM.Settings", None), "settings")
    settings = user.FindWindowW("SVM.Settings", None)
    send(settings, 273, 1, 0)
    wait(lambda: not user.FindWindowW("SVM.Settings", None), "save settings")
    for width, height in [(650, 605), (1200, 710), (996, 670)]:
        user.MoveWindow(w.HWND(window), 0, 0, width, height, True)
        rects = []
        for number in [120, 121, 108, 112]:
            r = w.RECT()
            assert user.GetWindowRect(w.HWND(control(number)), c.byref(r))
            rects.append(r)
        pane, entry, button, status = rects
        assert pane.bottom < entry.top == button.top and entry.right < button.left
        assert status.right < entry.left and button.right < width
    assert "GREEN" in text(120)
    # Confirm that losing activation keeps the resize area inside the dark client.
    for focused in (0, 1):
        send(window, 0x86, focused, 0)
        client, frame = w.RECT(), w.RECT()
        assert user.GetClientRect(w.HWND(window), c.byref(client))
        assert user.GetWindowRect(w.HWND(window), c.byref(frame))
        assert frame.right - frame.left == client.right and frame.bottom - frame.top == client.bottom
        snapshot(window, "manager" if focused else "inactive")
    click(503)
    send(control(120), 0x100, 0x24, 0)  # Home
    assert "Paused" not in text(112)
    line("while-scrolled")
    wait(lambda: "ECHO while-scrolled" in text(120), "scrolling does not freeze collection")
    send(control(120), 0x100, 0x23, 0)  # End
    click(500)
    needle = c.create_unicode_buffer("Orange")
    send(control(109), 12, 0, c.addressof(needle))
    for direction in (107, 114):
        click(direction)
        assert "Paused" in text(112)
        snapshot(control(120), "match")
        # At least one contiguous strip of the amber match background.
        assert bytes.fromhex("7ac0e800") * 4 in Path("match.bmp").read_bytes()
        click(116)
        assert "Paused" not in text(112)
    click(113)
    settings = user.FindWindowW("SVM.Settings", None)
    assert settings and not user.IsWindowVisible(w.HWND(user.GetDlgItem(settings, 207)))
    send(settings, 273, 225, 0)
    assert user.IsWindowVisible(w.HWND(user.GetDlgItem(settings, 207)))
    snapshot(settings, "advanced")
    send(settings, 273, 224, 0)
    if (os.cpu_count() or 0) <= 16:
        assert not user.IsWindowVisible(w.HWND(user.GetDlgItem(settings, 222)))
    send(settings, 273, 223, 0)
    snapshot(settings, "profile")
    send(settings, 273, 228, 0)
    send(settings, 273, 227, 0)
    send(settings, 273, 404, 0)
    send(settings, 273, 1, 0)
    import tomllib
    data = tomllib.loads(config.read_text(encoding="utf-8"))
    assert data["scripts"][0]["tab_color"] == "f6a26b"
    assert data["statistics"]["refresh_seconds"] == 300 and data["manager"]["output_batch_ms"] == 250
    click(105)
    settings = user.FindWindowW("SVM.Settings", None)
    snapshot(settings, "preferences")
    send(settings, 273, 225, 0)
    snapshot(settings, "output")
    send(settings, 273, 226, 0)
    snapshot(settings, "statistics")
    for number in [245, 272, 273, 274, 276, 277, 278, 279, 280, 243]:
        send(settings, 273, number, 0)
    send(settings, 273, 1, 0)
    assert all(key in text(112) for key in ["PeakWS", "Priv.WS", "CPU time", "Uptime", "I/O", "Mask", "Restarts 1"]), text(112)
    snapshot(window, "allstats")
    # Moving a live tab must move its process, input target and persisted profile together.
    r = w.RECT()
    assert user.GetWindowRect(w.HWND(control(500)), c.byref(r))
    send(control(500), 0x201, 1, 10 | (10 << 16))
    send(control(500), 0x202, 0, (r.right-r.left+12) | (10 << 16))
    assert text(501) == "Test 0" and "GREEN" in text(120), text(501)
    assert tomllib.loads(config.read_text(encoding="utf-8"))["scripts"][1]["name"] == "Test 0"
    line("tab-moved")
    wait(lambda: "ECHO tab-moved" in text(120), "moved tab input")

    click(106)
    settings = user.FindWindowW("SVM.Settings", None)
    for k in (230, 231):
        assert user.GetWindowLongPtrW(w.HWND(user.GetDlgItem(settings, k)), -21)
    send(settings, 273, 2, 0)
    user.ShowWindow(w.HWND(window), 6)
    time.sleep(1)
    start = time.monotonic()
    cpu, _, _ = sample()
    time.sleep(6)
    end, working, private = sample()
    elapsed = time.monotonic() - start
    print(f"Minimized 15 profiles / {elapsed:.1f} s / CPU delta {end-cpu:.5f} s / "
          f"working set {working / 2**20:.2f} MiB / private bytes {private / 2**20:.2f} MiB")
    # Exercise the tray restore path even on a CI host without Explorer.
    send(window, 0x8000 + 61, 1, 0x202)
    wait(lambda: user.IsWindowVisible(w.HWND(window)) and not user.IsIconic(w.HWND(window)), "restore")
    for i in range(15):
        click(500 + i)
        assert "PID " in text(112), text(112)
        click(101)
        wait(lambda: "Exited" in text(112) and "Exit 0" in text(112), f"stop {i}")
    send(window, 16, 0, 0)
    assert app.wait(timeout=10) == 0
    assert not (folder / "session.lock").exists()
    placement = (folder / "window.ini").read_text().split()
    assert placement[4] == "14", placement
    print("Desktop checks passed")
finally:
    if app.poll() is None:
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(app.pid)], check=False)
    config.unlink(missing_ok=True)
