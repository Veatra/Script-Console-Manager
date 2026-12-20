"""bridge.py 1.2.1 | Optional Windows console adapter for Script Console Manager.

Run only as a child of the manager. The inherited event is a cooperative
shutdown request. Keyboard mode is for scripts using msvcrt rather than
line input. All changes are local to this interpreter.
"""
import _thread
import _winapi
import os
import runpy
import sys
import threading


def wait_for_stop(handle):
    if _winapi.WaitForSingleObject(handle, _winapi.INFINITE) == 0:
        _thread.interrupt_main()


def enable_keys():
    import ctypes
    import msvcrt
    from ctypes import wintypes

    peek = ctypes.WinDLL("kernel32", use_last_error=True).PeekNamedPipe
    peek.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                     ctypes.c_void_p, ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
    peek.restype = wintypes.BOOL
    handle = msvcrt.get_osfhandle(0)
    msvcrt.setmode(0, os.O_BINARY)

    def kbhit():
        count = wintypes.DWORD()
        return bool(peek(handle, None, 0, None, ctypes.byref(count), None) and count.value)

    def getch():
        data = os.read(0, 1)
        if not data:
            raise EOFError("Manager input closed")
        return data

    msvcrt.kbhit = kbhit
    msvcrt.getch = getch


def enable_display():
    system = os.system

    def display_command(cmd):
        if isinstance(cmd, str):
            lower = cmd.strip().lower()
            if lower == "cls":
                print("\033[H\033[2J", end="", flush=True)
                return 0
            if lower.startswith("title "):
                return 0
        return system(cmd)

    os.system = display_command
    sys.stdout.isatty = lambda: True
    sys.stderr.isatty = lambda: True
    os.environ.setdefault("TERM", "xterm-256color")
    os.environ.setdefault("COLORTERM", "truecolor")
    # Prefer the script environment. The portable ZIP includes the real
    # Colorama package for scripts that disable color on legacy Windows.
    sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "vendor"))
    # Prevent Colorama from stripping escapes when the sink is a pipe.
    try:
        import colorama
    except ImportError:
        return
    init = colorama.init

    def init_for_viewer(autoreset=False, convert=None, strip=None, wrap=True):
        return init(autoreset=autoreset, convert=False, strip=False, wrap=wrap)

    colorama.init = init_for_viewer


def main():
    _, event, mode, ansi, path, *args = sys.argv
    path = os.path.abspath(path)
    sys.argv = [path, *args]
    sys.path.insert(0, os.path.dirname(path))
    # Retain the original marker for existing script integrations.
    os.environ["SCRIPT_VIEW_MANAGER"] = "1"
    os.environ["SCRIPT_CONSOLE_MANAGER"] = "1"
    threading.Thread(target=wait_for_stop, args=(int(event),), daemon=True).start()
    if mode == "keys":
        enable_keys()
    if ansi == "1":
        enable_display()
    runpy.run_path(path, run_name="__main__")


if __name__ == "__main__":
    main()
