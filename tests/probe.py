"""probe.py 1.1.0 | Local input, display and failure probe, no network."""
import os
import sys
import time

print("Unicode ─── ✓ äöü", "\033[38;5;208mOrange\033[0m", "\033[38;2;106;221;189mMint\033[0m")
if "retry" in sys.argv:
    from pathlib import Path
    marker = Path(__file__).with_name("retried.tmp")
    if not marker.exists():
        marker.touch()
        sys.exit(7)
    marker.unlink()
    print("RECOVERED")
if "colors" in sys.argv:
    # Matches scripts that opt out of color on non-TTY output.
    assert sys.stdout.isatty()
    import colorama
    colorama.init(autoreset=False)
    print(colorama.Fore.LIGHTGREEN_EX + "GREEN" + colorama.Style.RESET_ALL)
if "fail" in sys.argv:
    sys.exit(7)
if "flood" in sys.argv:
    for i in range(25000):
        print(f"Line {i} " + "x" * 150)
if "keys" in sys.argv:
    import msvcrt
    print("Press M, H or Q.")
    while True:
        if msvcrt.kbhit():
            key = msvcrt.getch()
            os.system("cls")
            print("KEY", key.hex(), flush=True)
            if key.lower() == b"q":
                break
        time.sleep(0.03)
else:
    try:
        for text in sys.stdin:
            print("ECHO", text.strip(), flush=True)
            if text.strip() == "quit":
                break
            if text.strip() == "wait":
                while True:
                    time.sleep(0.05)
    except KeyboardInterrupt:
        print("INTERRUPTED")
