"""desktop.py 1.0.0 | Exercise a clean, disposable Windows CI desktop only.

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
folder = Path(os.environ["LOCALAPPDATA"]) / "ScriptViewManager"
config = folder / "profiles.txt"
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


def sample():
    values = subprocess.check_output(
        ["powershell.exe", "-NoProfile", "-Command",
         f"$p = Get-Process -Id {app.pid}; "
         "@($p.CPU, $p.WorkingSet64, $p.PrivateMemorySize64) | ConvertTo-Json -Compress"],
        text=True)
    return json.loads(values)


profiles = ["SVM1 0 15"]
for i in range(15):
    args = "keys" if i == 1 else "retry" if i == 2 else "flood" if i == 3 else ""
    strings = [f"Test {i}", str(Path(__file__).with_name("probe.py").resolve()),
               args, "", sys.executable, "", "q" if i == 1 else "quit"]
    profiles.append(" ".join(json.dumps(s, ensure_ascii=False) for s in strings)
                    + f" {int(i == 1)} 2 32 11 8 1 {int(i == 2)} {int(i == 1)} 1 1")
with config.open("x", encoding="utf-8") as file:
    file.write("\n".join(profiles))
app = subprocess.Popen([r"build\ScriptViewManager.exe"])
try:
    wait(lambda: user.FindWindowW("SVM.Main", None), "window")
    window = user.FindWindowW("SVM.Main", None)
    wait(lambda: "Orange" in text(120), "autostart and RichEdit")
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
    before = text(112).split("PID ")[1].split()[0]
    click(102)
    wait(lambda: "PID " in text(112) and f"PID {before} " not in text(112)
         and "Orange" in text(120), "graceful restart")
    click(105)
    wait(lambda: user.FindWindowW("SVM.Settings", None), "settings")
    settings = user.FindWindowW("SVM.Settings", None)
    send(settings, 273, 1, 0)
    wait(lambda: not user.FindWindowW("SVM.Settings", None), "save settings")
    user.ShowWindow(w.HWND(window), 6)
    time.sleep(1)
    start = time.monotonic()
    cpu, _, _ = sample()
    time.sleep(6)
    end, working, private = sample()
    elapsed = time.monotonic() - start
    print(f"Minimized 15 profiles / {elapsed:.1f} s / CPU delta {end-cpu:.5f} s / "
          f"working set {working / 2**20:.2f} MiB / private bytes {private / 2**20:.2f} MiB")
    user.ShowWindow(w.HWND(window), 9)
    for i in range(15):
        click(500 + i)
        assert "PID " in text(112), text(112)
        click(101)
        wait(lambda: "code 0" in text(112), f"stop {i}")
    send(window, 16, 0, 0)
    assert app.wait(timeout=10) == 0
    assert not (folder / "session.lock").exists()
    print("Desktop checks passed")
finally:
    if app.poll() is None:
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(app.pid)], check=False)
    config.unlink(missing_ok=True)
