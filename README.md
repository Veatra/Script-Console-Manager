# Script View Manager 1.0.0

A dark native Windows x64 application for watching several independent Python processes in one window. Each profile gets a tab, a bounded in-memory history and its own pipes. The left column controls the selected process. The manager never writes captured output to disk.

## Start here

1. Download the **ScriptViewManager-x64** artifact from a successful [Windows build](https://github.com/Veatra/Script-view-manager/actions/workflows/windows.yml), or build locally. Extract the complete ZIP into a trusted folder. Keep **bridge.py** beside **ScriptViewManager.exe**.
2. Launch the manager. Open **Add script**, browse to a .py file and select the python.exe from its installation or virtual environment. Use the actual interpreter, not py.exe or pythonw.exe. The default python.exe is resolved through Windows executable search.
3. Enter only the script arguments in **Launch arguments**. Quote values with spaces using Windows command-line rules. Leave the working directory blank to use the script's folder. Keep your original environment variables and dependencies available to the manager.
4. Save, then click **Start**. After checking input and shutdown, enable **Start with manager** for each desired profile. The settings dropdown marks those profiles with an asterisk. **App starts minimized** applies globally. This does not register Windows logon startup.
5. For a safe test, use **tests/probe.py** from the source repository. Use Line input with stop command `quit`, or Hotkeys with argument `keys`, Dashboard clears enabled and stop command `q`. Use argument `fail` to test failure handling or `flood` for a burst of output.

Settings are stored in **%LOCALAPPDATA%\\ScriptViewManager\\profiles.txt**. Save before switching profiles. Changes apply on the next launch of that script. Command-line arguments are stored as plain text, so keep secrets in the script's normal environment or credential store. Only run trusted programs.

## Input and display

| Mode | Use for | Default stop request |
| --- | --- | --- |
| Python / Line input | Python input(), standard output, logging, global keyboard hooks | Python interrupt and input EOF |
| Python / Hotkeys | Polling msvcrt.kbhit() and reading ASCII msvcrt.getch() | Python interrupt |
| Python / Direct | Unmodified interpreter startup, standard streams only | Input EOF |
| Program / UTF-8 | Executables that accept redirected streams and emit UTF-8 | Input EOF |

Selecting a tab focuses its input field or hotkey output pane. Type a line and press Enter, or press single ASCII keys in Hotkeys mode. Ctrl+Tab and Ctrl+Shift+Tab cycle tabs. Ctrl+F focuses search, Enter finds the next match, and Escape refocuses the script. Search pauses the displayed view. Pause before selecting or scrolling through active output. Capture continues while paused or minimized. Switching tabs resumes live output. The blue underline indicates unread output. A green dot means running, amber indicates a pending retry. The status area shows the selected process working set, including shared pages.

Python modes use unbuffered output and UTF-8 standard streams. Direct mode bypasses the adapter. The other Python modes use runpy and a local interrupt watcher. In Hotkeys or Dashboard mode the adapter also maps simple os.system("cls") calls to ANSI clears, suppresses console title commands, advertises a terminal on stdout and preserves Colorama escape codes. Use Direct mode if startup behavior or terminal detection causes problems. Global hooks belong to the script and can remain active on inactive tabs. Disable **Enable input** to prevent user forwarding. Stop commands are independent.

The shared Windows RichEdit control uses Consolas with system font fallback. Installed fonts determine glyph and emoji coverage. Colors include ANSI 16, 256, and 24-bit RGB. Bold, italics, underline, strikethrough, backspace, carriage returns and basic line erasure are supported. Turn on **Dashboard clears** to discard earlier frames on ESC[2J or ESC[3J. Scripts can send ESC[H followed by ESC[2J before a replacement frame. No frame boundaries are guessed from timing. Terminal width queries use the script's fallback. Full cursor addressing, interactive CMD sessions, raw console API calls, arrow/function keys and color emoji fidelity are outside this version's scope.

History is in units of 1,024 Unicode code points, with an additional line count cap. Most scripts can use 8–32 units. Lines wrap internally at 8,192 code points. Each styled cell uses 16 bytes before allocator overhead. The active display incurs extra costs. More than 2,048 unique colors in one view fall back to the default. Error highlighting recognizes common error strings. Stdout and stderr are merged.

## Process lifetime

* Normal priority and empty affinity inherit ordinary CPU availability. A hexadecimal affinity mask of `3` selects logical processors 0 and 1, `C` selects 2 and 3. Only CPUs available in the manager's processor group are accepted. The launcher applies scheduling constraints before resuming the process.
* A custom stop command overrides the default request. It is sent with a newline in line-based modes and literally in Hotkeys. Python interrupts are cooperative. Long native calls and certain blocked reads can delay them. Restart waits for the old process to exit. If shutdown stalls, check the script before confirming **Force stop**. A force stop cancels a pending restart. The manager only terminates the selected root process. External programs launched by scripts may survive.
* Optional **Restart on failure** retries nonzero exits after 2, 4, 8, 16 and 32 seconds. A run longer than a minute resets the failure counter. Manual stops, clean exits and invalid launches do not trigger recovery. Cancelling a retry leaves the profile stopped. Each launch starts fresh output history. Avoid retries for tasks with non-repeatable side effects.
* Minimize to keep the scripts running. Closing requests shutdown with confirmation. A session mutex prevents duplicate managers. After an abnormal manager exit, the next launch skips autostart and warns you to check surviving processes. A manager crash can break child pipes and lose in-memory history. There is no separate collector or reconnection to pre-existing processes.
* Independent blocking readers keep draining while hidden, independent writers isolate stalled input and exit watchers sleep on process handles. Only the visible tab is rendered. The manager skips rendering and working-set sampling while minimized. Output bursts can still cause backpressure if a child writes faster than its reader can drain.

## Build and verification

Run **build.cmd test** from an x64 Visual Studio 2022 Native Tools prompt with CPython 3.12 on PATH. The application targets Windows 8.1 x64 and later. CI uses Windows Server 2022. Test the actual target before relying on unattended launches. The disposable desktop integration test requires a clean GitHub-hosted runner.

An alternative cross-build with MinGW-w64 POSIX threads uses this command from the project root.

```sh
x86_64-w64-mingw32-g++-posix -std=c++17 -Wall -Wextra -DNOMINMAX -D_WIN32_WINNT=0x0603 -DUNICODE -D_UNICODE -municode -mwindows -O2 -s -static src/main.cpp -o ScriptViewManager.exe -lgdi32 -lcomdlg32 -lshell32 -lpsapi -lcomctl32
```

The parser and backoff test also runs on Linux with `g++ -std=c++17 tests/screen.cpp -o screen && ./screen`.
