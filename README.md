# Script Console Manager 1.2.1

A dark native Windows x64 application for watching several independent Python processes in one window. Each profile gets a tab, a bounded in-memory history and its own pipes. The left column controls the selected process. The manager never writes captured output to disk.

## Start here

1. Download [the latest Windows x64 release](https://github.com/Veatra/Script-Console-Manager/releases/latest/download/ScriptConsoleManager-win64.zip), or build locally. Extract the complete ZIP into a trusted, writable folder. Keep **bridge.py** and the **vendor** directory beside **ScriptConsoleManager.exe**.
2. Launch the manager. Open **Add**, browse to a .py file and select the python.exe from its installation or virtual environment. Use the actual interpreter, not py.exe or pythonw.exe. The default python.exe is resolved through Windows executable search.
3. Enter only the script arguments in **Arguments**. Quote values with spaces using Windows command-line rules. Leave the working directory blank to use the script's folder. Keep your original environment variables and dependencies available to the manager.
4. Save, then click the play icon. New profiles default to **Start with manager** and **Restart on failure**. Disable retries for jobs with non-repeatable effects. **Settings → General → Start minimized** applies globally. This does not register Windows logon startup.
5. For a safe test, use **tests/probe.py** from the source repository. Use Line input with stop command `quit`, or Single key with argument `keys`, Dashboard enabled and stop command `q`. Use argument `fail` to test failure handling or `flood` for a burst of output.

Use **Add** for a new profile and **Edit** for the selected tab. Click logical processor numbers for CPU affinity or **Clear** to inherit the Windows default. All selects every available CPU explicitly. Invert flips the selection. The arrow appears only for more than 16 available CPUs. **Advanced** contains the working folder, stop command and timeout. Pick a tab color or enter a six-digit RGB value. Drag unused space beside the tabs to move the window, double-click it to maximize, or resize from the edges.

## Portable settings

The first launch writes **config.toml** beside the executable. When updating from v1.2.0, keep your existing config.toml and window.ini beside the renamed executable. This release starts fresh. Previous AppData profiles stay untouched and are not imported. Save before switching profiles. Changes to a running profile apply on its next launch. The manager stores normal window bounds, maximization and tab index separately in **window.ini**. It uses **session.lock** to detect interrupted sessions.

**General** controls the tray, startup delay, close behavior, optional unread marks and refresh intervals. The statistics default is 300 seconds, the maximum 900,000 seconds. Output batching defaults to 250 ms, the maximum is 900,000,000 ms. Windows can round very short timers up. Process exits and restarts have independent notifications. Minimized windows continue draining all pipes without sampling or repainting.

**Output** controls the background, palette, font and scroll behavior. The preferred face is Iosevka Fixed SS03 with Consolas fallback. Install fonts before starting the manager. Bold applies to the whole view. Individual ANSI bold and explicit RGB colors are retained. Apply history or font size to all only if you intend to change existing profiles.

**Statistics** selects the compact sidebar rows. Private and PeakP show private commit. RAM and PeakWS include shared resident pages. The optional Priv.WS counts nonshareable resident pages at most once per 180 seconds per process, with a temporary query buffer capped near 1 MiB. A dash means unavailable, including for large working sets above roughly 508 MiB with 4 KiB pages. CPU percentage uses deltas across samples divided by processor count. The first reading needs a second sample. CPU time sums kernel and user time. Uptime measures elapsed time. I/O includes read, write and other transfers. Processes gives a one-time overview of managed root processes.

Drag a tab onto another tab on its page to reorder it. Right-click a tab for profile, folder and process commands. Startup follows ascending **Advanced → Startup order**, with tab order breaking ties. **General → Delay between starts** spaces autostarts. Quit from the context menu or press Ctrl+Q if Close minimizes. Left-click the tray icon to restore.

## Input and display

| Mode | Use for | Default stop request |
| --- | --- | --- |
| Python / Line input | Python input(), standard output, logging, global keyboard hooks | Python interrupt and input EOF |
| Python / Single key | Polling msvcrt.kbhit() and reading ASCII msvcrt.getch() | Python interrupt |
| Python / Direct | Unmodified interpreter startup, standard streams only | Input EOF |
| Executable / UTF-8 | Executables that accept redirected streams and emit UTF-8 | Input EOF |

Choose the launcher, input, display and encoding separately. Python additionally offers the ANSI adapter or Direct. Disabled input prevents forwarding while allowing a configured stop command. Single key sends ASCII bytes. Only the Python adapter emulates msvcrt. Discard output drains bytes without parsing, retaining history or painting script output.

CMD runs a batch file or, with the path blank, executes the Arguments field through the system cmd.exe /D /V:OFF /S /C. Use only trusted commands and arguments. Batch paths containing percent signs are rejected to avoid variable expansion. This mode does not emulate an interactive terminal. Automatic decoding uses UTF-8 for Python and executables and the system OEM page for CMD. Windows code page uses the system ANSI page. Choose a matching encoding for the actual output of external tools. Python's stream encoding is controlled by this setting.

Selecting a tab focuses its input field or keyboard output pane. Type a line and press Enter, or press single ASCII keys in Single key mode. Ctrl+Tab and Ctrl+Shift+Tab cycle tabs. Ctrl+F focuses search, Enter finds the next match, Shift+Enter finds the previous one, and Escape refocuses the script. The active match uses amber, other matches use darker gold, and selections use mint. Drag over text and press Ctrl+C to copy. Ctrl+A selects all. Drag a scrollbar thumb or scroll with the mouse wheel (Shift for horizontal). Use **Latest** to return to live output. Search pauses the displayed view. Smart follow stops at upward scroll and resumes at the bottom. Always follows each refresh, Disabled keeps the current position subject to eviction. Pause freezes the snapshot independently. Capture continues while paused or minimized. Switching tabs resumes live output. The amber underline indicates unread output. A colored dot means running, amber indicates a pending retry.

Python modes use unbuffered output and UTF-8 standard streams by default. Direct mode bypasses the adapter. The other Python modes use runpy and a local interrupt watcher. With the ANSI adapter enabled (the default), the adapter also maps simple os.system("cls") calls to ANSI clears, suppresses console title commands, advertises a terminal on stdout and preserves Colorama escape codes. Use Direct mode if startup behavior or terminal detection causes problems. Global hooks belong to the script and can remain active on inactive tabs. Select **Disabled** input to prevent user forwarding. Stop commands are independent.

For a Python CPU dashboard, select **Python / Line input**, **ANSI adapter** and **Dashboard**, save and restart the script. The adapter makes stdout and stderr report terminal support, preserves ANSI sequences, and offers the included Colorama 0.4.6 fallback if your environment lacks it. Direct mode bypasses this. Colorama is distributed with its license in vendor. The custom console icon combines a dark terminal with the blue and yellow Python mark adapted from Devicon. The Python logo is a trademark of the Python Software Foundation. This independent project is not affiliated with the Python Software Foundation.

The visible-row renderer uses GDI and Uniscribe with fixed cell widths and system fallback. Installed fonts determine glyph and emoji coverage. Colors include ANSI 16, 256, and 24-bit RGB. Bold, italics, underline, strikethrough, backspace, carriage returns and basic line erasure are supported. Turn on **Dashboard** to discard earlier frames on ESC[2J or ESC[3J. Scripts can send ESC[H followed by ESC[2J before a replacement frame. No frame boundaries are guessed from timing. Terminal width queries use the script's fallback. Full cursor addressing, interactive CMD sessions, raw console API calls, arrow/function keys and color emoji fidelity are outside this version's scope.

### History memory budget

| Preset | KiB | Rows |
|---|---:|---:|
| Minimal | 128 | 2,048 |
| Small | 256 | 4,096 |
| Medium | 512 | 8,192 |
| Large (default) | 1,024 | 16,384 |
| High | 2,048 | 32,768 |
| Very high | 4,096 | 65,536 |
| Custom | 16–65,536 | KiB × 16 |

The first limit reached evicts the oldest lines. Storage grows on demand. The budget counts vector capacities, line records, list links, the in-progress row and an allowance for shared ownership. Allocator overhead, temporary conversions, search results and the visible or paused snapshot are additional. Finished rows share text and style runs with the viewer. The mutable line supports carriage returns and wraps at 8,192 code points or earlier for small custom budgets. The grid uses one cell per code point. Complex combining sequences and double-width symbols can have imperfect alignment. Error highlighting recognizes common error strings. Stdout and stderr are merged.

## Process lifetime

* Normal priority and empty affinity inherit ordinary CPU availability. A hexadecimal affinity mask of `3` selects logical processors 0 and 1, `C` selects 2 and 3. Only CPUs available in the manager's processor group are accepted. The launcher applies scheduling constraints before resuming the process.
* A custom stop command overrides the default request. It is sent with a newline in line-based modes and literally in Single key. Python interrupts are cooperative. Long native calls and certain blocked reads can delay them. Restart waits for the old process to exit. If shutdown stalls, check the script before confirming **Force stop**. A force stop cancels a pending restart. The manager only terminates the selected root process. External programs launched by scripts may survive.
* Optional **Restart on failure** retries nonzero exits after 2, 4, 8, 16 and 32 seconds by default. Change the initial delay and maximum attempts in Advanced. Each retry doubles the delay up to one day. A run longer than a minute resets the failure counter. Manual stops, clean exits and invalid launches do not trigger recovery. Cancelling a retry leaves the profile stopped. Each launch starts fresh output history. Avoid retries for tasks with non-repeatable side effects.
* Minimize to keep the scripts running. Closing requests shutdown with confirmation. A session mutex prevents duplicate managers. After an abnormal manager exit, the next launch skips autostart and warns you to check surviving processes. A manager crash can break child pipes and lose in-memory history. There is no separate collector or reconnection to pre-existing processes.
* Independent blocking readers keep draining while hidden, independent writers isolate stalled input and exit watchers sleep on process handles. Only the visible tab is rendered. The manager skips rendering and working-set sampling while minimized. Output bursts can still cause backpressure if a child writes faster than its reader can drain.

## Editing all profiles as text

Open the configuration folder from Settings and quit before editing. A UI save rewrites the file with standard comments and omits inherited values. Custom comments and formatting are not preserved. Use UTF-8 and single-quoted literal Windows paths. Environment overrides use one NAME=value per line in Advanced. They and command-line arguments are stored in plain text. Keep secrets in the inherited environment or a credential store.

```toml
[manager]
startup_delay_ms = 250
output_batch_ms = 250
follow = "smart"
close = "ask"

[statistics]
refresh_seconds = 300

[defaults]
history_kib = 1024
autostart = false
restart_on_failure = false

[[scripts]]
name = "Monitor"
path = 'C:\Scripts\monitor.py'
interpreter = 'C:\Python312\python.exe'
display = "dashboard"
input = "key"
startup_order = 1
environment = { EXAMPLE = "value" }

[[scripts]]
name = "Check"
launcher = "cmd"
arguments = "echo Ready"
input = "disabled"
startup_order = 2
```

Up to 64 profiles are supported. Unknown keys and invalid types stop loading before any script launches. The generated defaults and this example use TOML 1.0.

## Build and verification

Run **build.cmd test** from an x64 Visual Studio 2022 Native Tools prompt with CPython 3.12 on PATH. The application targets Windows 8.1 x64 and later. CI uses Windows Server 2022. Test the actual target before relying on unattended launches. The disposable desktop integration test requires a clean GitHub-hosted runner.

The build uses the checked-in multi-resolution icon from assets/console.ico and verifies a pinned toml++ 3.4.0 single header (MIT) at build time, statically links the Microsoft runtime, and uses pip to install the pinned Colorama wheel into the portable vendor directory. No system-wide installation is needed. The release job publishes the original artifact ZIP after checking its digest. Only successful builds on main can publish. Pull requests have read-only permissions.

The parser and backoff test also runs on Linux with `g++ -std=c++17 tests/screen.cpp -o screen && ./screen`.

For the history comparison, save the 1.1.0 screen header under build/old.hpp with namespace svm renamed to baseline. Compile tests/bench.cpp with C++17 and optimization. It reports the median of seven CPU-time samples with identical retained data. It excludes drawing, process overhead and allocator internals.
