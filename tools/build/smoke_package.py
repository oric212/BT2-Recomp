"""Starts a release package from a clean folder and checks its log (docs/plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md, R11).

The package folder is copied to a new folder outside the repository, the player's disc image is linked into its
`data` folder (a hard link where the drive allows, else a copy), `bt2-game.exe` runs for the given time and is then
closed, and `user/last-run.log` is read: the check fails when the game ended early, wrote no log, or the log holds an
error, a crash or a stop reason.

    python tools/build/smoke_package.py --package dist/BT2-Recomp-v0.3 --disc <iso> [--seconds 40] [--settings <file>]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

# Lines that mean the run went wrong (the crash handler, the stop reasons, a failed check at a boundary).
BAD = ('error', 'crash', 'exception', 'access violation', 'stopped:', 'unsupported', 'fatal', 'assert')
# Lines that name those words without a fault (the Vulkan loader lists the PC's layers, such as LunarG's
# crash_diagnostic one, by name).
FINE = ('0 errors', 'no error', 'without an error', 'errors: 0', 'found layer:')


def problems(log_text):
    """The log's lines that report a fault."""
    found = []
    for line in log_text.splitlines():
        low = line.lower()
        if any(word in low for word in BAD) and not any(word in low for word in FINE):
            found.append(line.strip())
    return found


def programs_in(folder):
    """The running processes whose program lies in the folder (bt2-game.exe starts the runtime, which owns the window)."""
    import ctypes
    from ctypes import wintypes
    kernel32 = ctypes.windll.kernel32
    pids = (wintypes.DWORD * 4096)()
    size = wintypes.DWORD()
    ctypes.windll.psapi.EnumProcesses(pids, ctypes.sizeof(pids), ctypes.byref(size))
    inside = set()
    root = str(folder.resolve()).lower()
    for pid in pids[:size.value // ctypes.sizeof(wintypes.DWORD)]:
        handle = kernel32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            continue
        name = ctypes.create_unicode_buffer(1024)
        length = wintypes.DWORD(1024)
        if kernel32.QueryFullProcessImageNameW(handle, 0, name, ctypes.byref(length)):
            if name.value.lower().startswith(root):
                inside.add(pid)
        kernel32.CloseHandle(handle)
    return inside


def close_windows(pids):
    """Asks those processes' windows to close, as the player's close button does (the log is written on the way out)."""
    import ctypes
    from ctypes import wintypes
    user32 = ctypes.windll.user32
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value in pids and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(each, 0)
    for hwnd in found:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
    return bool(found)


def stop_all(folder):
    """Ends whatever still runs from the folder, so it can be deleted."""
    for pid in programs_in(folder):
        subprocess.run(['taskkill', '/F', '/PID', str(pid)], capture_output=True)


def place_disc(disc, folder):
    target = folder / disc.name
    try:
        os.link(disc, target)
    except OSError:
        shutil.copy2(disc, target)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--package', required=True, type=Path, help='the package folder made by package.py')
    parser.add_argument('--disc', required=True, type=Path)
    parser.add_argument('--seconds', type=float, default=40)
    parser.add_argument('--settings', type=Path, help="an older version's settings file to start with")
    parser.add_argument('--keep', action='store_true', help='keep the test folder')
    args = parser.parse_args()
    if not (args.package / 'bt2-game.exe').is_file():
        sys.exit(f'No bt2-game.exe in {args.package}')
    if not args.disc.is_file():
        sys.exit(f'No disc image at {args.disc}')

    # Outside the repository, on the disc's drive (so the disc can be hard-linked).
    base = Path(args.disc.resolve().anchor) / 'bt2-smoke'
    base.mkdir(exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix='run-', dir=base))
    folder = root / args.package.name
    shutil.copytree(args.package, folder)
    place_disc(args.disc.resolve(), folder / 'data')
    # Settings that name the disc, so bt2-game.exe starts the game instead of the launcher (fullscreen off, so the
    # test does not take the screen); or an older version's settings file, to check it still reads.
    (folder / 'user').mkdir(exist_ok=True)
    if args.settings:
        # Always in a window: a fullscreen test takes the screen of whoever uses the PC.
        lines = [line for line in args.settings.read_text(encoding='utf-8').splitlines()
                 if not line.startswith('fullscreen')]
        (folder / 'user' / 'settings').write_text('\n'.join(lines + ['fullscreen = 0']) + '\n', encoding='utf-8')
    else:
        (folder / 'user' / 'settings').write_text(f'disc = {args.disc.name}\nfullscreen = 0\n', encoding='utf-8')
    print(f'Test folder: {folder}')

    game = subprocess.Popen([str(folder / 'bt2-game.exe')], cwd=folder)
    start = time.monotonic()
    while time.monotonic() - start < args.seconds and game.poll() is None:
        time.sleep(0.5)
    ran = time.monotonic() - start
    early = game.poll()
    if early is None:
        closed = close_windows(programs_in(folder))
        try:
            game.wait(20)
        except subprocess.TimeoutExpired:
            failures_on_close = 'the game did not close' + ('' if closed else ' (no window found)')
        else:
            failures_on_close = None
        stop_all(folder)
    else:
        failures_on_close = None

    log = folder / 'user' / 'last-run.log'
    text = log.read_text(encoding='utf-8', errors='replace') if log.is_file() else ''
    failures = []
    if early is not None:
        failures.append(f'the game ended after {ran:.0f} s with code {early}')
    if not text:
        failures.append('no user/last-run.log')
    if failures_on_close:
        failures.append(failures_on_close)
    failures += problems(text)
    if not args.keep:
        shutil.rmtree(root, ignore_errors=True)
    if failures:
        print('Smoke test FAILED:')
        for f in failures[:40]:
            print('  ' + f)
        sys.exit(1)
    print(f'Smoke test passed: {ran:.0f} s, {len(text.splitlines())} log lines, no fault.')


if __name__ == '__main__':
    main()
