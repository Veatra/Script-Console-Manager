# Script View Manager 1.1.0

A dark native Windows x64 application for watching several independent Python processes in one window. Each profile gets a tab, a bounded in-memory history and its own pipes. The left column controls the selected process. The manager never writes captured output to disk.

## Start here

1. Download [the latest Windows x64 release](https://github.com/Veatra/Script-view-manager/releases/latest/download/ScriptViewManager-win64.zip), or build locally. Extract the complete ZIP into a trusted folder. Keep **bridge.py** and the **vendor** directory beside **ScriptViewManager.exe**.
2. Launch the manager. Open **Add**, browse to a .py file and select the python.exe from its installation or virtual environment. Use the actual interpreter, not py.exe or pythonw.exe. The default python.exe is resolved through Windows executable search.
3. Enter only the script arguments in **Arguments**. Quote values with spaces using Windows command-line rules. Leave the working directory blank to use the script's folder. Keep your original environment variables and dependencies available to the manager.
4. Save, then click the play icon. New profiles default to **Start with manager** and **Restart on failure**. Disable retries for jobs with non-repeatable effects. **Settings → Start minimized** applies globally. This does not register Windows logon startup.
5. For a safe test, use **tests/probe.py** from the source repository. Use Line input with stop command `quit`, or Single-key controls with argument `keys`, Dashboard clears enabled and stop command `q`. Use argument `fail` to test failure handling or `flood` for a burst of output.

Use **Add** for a new profile and **Edit** for the selected tab. Click logical processor numbers for CPU affinity or **Auto** for all available CPUs. The arrow switches groups of 16. **Advanced** contains the working folder, stop command and timeout. Pick a tab color or enter a six-digit RGB value. Drag unused space beside the tabs to move the window, double-click it to maximize, or resize from the edges.

The **Settings** button opens manager options. Choose sidebar statistics, one or two tab rows, mouse scrolling, search sensitivity, output batching, input visibility and defaults for new profiles. The two bulk buttons apply new history or font defaults to existing profiles when saved. Private memory is committed private bytes. Resident is the full working set including shared pages. Sampling stops while minimized.

Settings are stored in **%LOCALAPPDATA%\\ScriptViewManager\\profiles.txt**. Save before switching profiles. Changes apply on the next launch of that script. Command-line arguments are stored as plain text, so keep secrets in the script's normal environment or credential store. Only run trusted programs.

## Input and display

| Mode | Use for | Default stop request |
| --- | --- | --- |
| Python / Line input | Python input(), standard output, logging, global keyboard hooks | Python interrupt and input EOF |
| Python / Single-key controls | Polling msvcrt.kbhit() and reading ASCII msvcrt.getch() | Python interrupt |
| Python / Direct | Unmodified interpreter startup, standard streams only | Input EOF |
| Program / UTF-8 | Executables that accept redirected streams and emit UTF-8 | Input EOF |

Selecting a tab focuses its input field or keyboard output pane. Type a line and press Enter, or press single ASCII keys in Single-key controls mode. Ctrl+Tab and Ctrl+Shift+Tab cycle tabs. Ctrl+F focuses search, Enter finds the next match, Shift+Enter finds the previous one, and Escape refocuses the script. Matches use amber, selections use mint. Drag over text and press Ctrl+C to copy. Ctrl+A selects all. Drag a scrollbar thumb or scroll with the mouse wheel (Shift for horizontal). Use **Latest** to return to live output. Search pauses the displayed view. Pause before selecting or scrolling through active output. Capture continues while paused or minimized. Switching tabs resumes live output. The amber underline indicates unread output. A colored dot means running, amber indicates a pending retry.

Python modes use unbuffered output and UTF-8 standard streams. Direct mode bypasses the adapter. The other Python modes use runpy and a local interrupt watcher. With the ANSI adapter enabled (the default), the adapter also maps simple os.system("cls") calls to ANSI clears, suppresses console title commands, advertises a terminal on stdout and preserves Colorama escape codes. Use Direct mode if startup behavior or terminal detection causes problems. Global hooks belong to the script and can remain active on inactive tabs. Disable **Enable input** to prevent user forwarding. Stop commands are independent.

For a Python CPU dashboard, select **Python / Line input**, **ANSI adapter** and **Dashboard clears**, save and restart the script. The adapter makes stdout and stderr report terminal support, preserves ANSI sequences, and offers the included Colorama 0.4.6 fallback if your environment lacks it. Direct mode bypasses this. Colorama is distributed with its license in vendor. The Python icon comes from the build interpreter. This independent project is not affiliated with the Python Software Foundation.

The visible-row renderer uses GDI and Uniscribe with Consolas and system fallback. Installed fonts determine glyph and emoji coverage. Colors include ANSI 16, 256, and 24-bit RGB. Bold, italics, underline, strikethrough, backspace, carriage returns and basic line erasure are supported. Turn on **Dashboard clears** to discard earlier frames on ESC[2J or ESC[3J. Scripts can send ESC[H followed by ESC[2J before a replacement frame. No frame boundaries are guessed from timing. Terminal width queries use the script's fallback. Full cursor addressing, interactive CMD sessions, raw console API calls, arrow/function keys and color emoji fidelity are outside this version's scope.

History is shown in characters (Unicode code points), rounded up to 1,024-character blocks. New profiles default to 131,072. The row cap is the character limit divided by 24. Storage grows with actual output. Lines wrap internally at 8,192 code points. Each styled cell uses 16 bytes before allocator overhead. The active display incurs extra costs. The grid uses one cell per code point. Complex combining sequences and double-width symbols can have imperfect alignment. Error highlighting recognizes common error strings. Stdout and stderr are merged.

## Process lifetime

* Normal priority and empty affinity inherit ordinary CPU availability. A hexadecimal affinity mask of `3` selects logical processors 0 and 1, `C` selects 2 and 3. Only CPUs available in the manager's processor group are accepted. The launcher applies scheduling constraints before resuming the process.
* A custom stop command overrides the default request. It is sent with a newline in line-based modes and literally in Single-key controls. Python interrupts are cooperative. Long native calls and certain blocked reads can delay them. Restart waits for the old process to exit. If shutdown stalls, check the script before confirming **Force stop**. A force stop cancels a pending restart. The manager only terminates the selected root process. External programs launched by scripts may survive.
* Optional **Restart on failure** retries nonzero exits after 2, 4, 8, 16 and 32 seconds. A run longer than a minute resets the failure counter. Manual stops, clean exits and invalid launches do not trigger recovery. Cancelling a retry leaves the profile stopped. Each launch starts fresh output history. Avoid retries for tasks with non-repeatable side effects.
* Minimize to keep the scripts running. Closing requests shutdown with confirmation. A session mutex prevents duplicate managers. After an abnormal manager exit, the next launch skips autostart and warns you to check surviving processes. A manager crash can break child pipes and lose in-memory history. There is no separate collector or reconnection to pre-existing processes.
* Independent blocking readers keep draining while hidden, independent writers isolate stalled input and exit watchers sleep on process handles. Only the visible tab is rendered. The manager skips rendering and working-set sampling while minimized. Output bursts can still cause backpressure if a child writes faster than its reader can drain.

## Editing all profiles as text

Open the configuration folder from Settings, then **quit the manager** before editing profiles.txt. Back up the file first. The reader accepts v1 profiles and writes v2 when you save. Use UTF-8 without a BOM. Keep fields in this order. Boolean fields use 0 or 1.

```text
SVM2 startMinimized profileCount
privateBytes workingSet uptime inputMode showPid showInput caseSensitive follow rows batchMs sampleSeconds wheelLines defaultHistoryBlocks defaultFont
"name" "path" "arguments" "folder" "interpreter" "affinity" "stop" mode priority historyBlocks fontPoints timeoutSeconds autostart restart dashboard errorHighlight input RRGGBB ansi
```

Repeat the final line per script. Double backslashes and escape quotes inside strings. Mode is 0 for line input, 1 for single keys, 2 for direct Python or 3 for a program. Priority runs from 0 (idle) through 2 (normal) to 4 (high). History uses 8–512 blocks of 1,024 characters. Use six hex digits without a leading hash for colors. Invalid settings prevent startup. Restore your backup or rename the file for a fresh configuration.

## Build and verification

Run **build.cmd test** from an x64 Visual Studio 2022 Native Tools prompt with CPython 3.12 on PATH. The application targets Windows 8.1 x64 and later. CI uses Windows Server 2022. Test the actual target before relying on unattended launches. The disposable desktop integration test requires a clean GitHub-hosted runner.

The build extracts the Python icon, statically links the Microsoft runtime, and uses pip to install the pinned Colorama wheel into the portable vendor directory. No system-wide installation is needed. The release job publishes the original artifact ZIP after checking its digest. Only successful builds on main can publish. Pull requests have read-only permissions.

The parser and backoff test also runs on Linux with `g++ -std=c++17 tests/screen.cpp -o screen && ./screen`.
