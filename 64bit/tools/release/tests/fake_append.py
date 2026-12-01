"""One line appended to a file, whole, while other processes append to it too (ticket 0954).

The fake tools of these tests log each call by appending a line to one file ($FAKE_CALLS and others). Python's
open(path, 'a') on Windows does not append atomically between processes: the C runtime emulates O_APPEND with a seek
to the end of file before each write, so two processes that write at the same moment can both write at the same
offset, and one line is lost (test_validated_tier_major's two parallel local jobs lost one of their two longgames
calls this way, 2026-11-29). Here the file is opened with FILE_APPEND_DATA as its only data access, and the system
places each WriteFile at the end of file itself. Elsewhere O_APPEND does the same.

research/06-tooling-and-workflows/validation-tiers.md, "Fake tools and concurrent appends (ticket 0954)".
"""
import os

if os.name == 'nt':
    import ctypes
    from ctypes import wintypes

    _k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    _k32.CreateFileW.restype = wintypes.HANDLE
    _k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                                 wintypes.DWORD, wintypes.HANDLE]
    _k32.WriteFile.restype = wintypes.BOOL
    _k32.WriteFile.argtypes = [wintypes.HANDLE, wintypes.LPCVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD),
                               wintypes.LPVOID]
    _k32.CloseHandle.argtypes = [wintypes.HANDLE]
    _FILE_APPEND_DATA = 0x0004
    _SHARE_ALL = 0x1 | 0x2 | 0x4           # read, write, delete: readers and other appenders are not refused
    _OPEN_ALWAYS = 4
    _FILE_ATTRIBUTE_NORMAL = 0x80
    _INVALID = wintypes.HANDLE(-1).value


def append_line(path, text: str) -> None:
    """Append text and a newline to path (created if missing) in one write that no other appender can overlap."""
    data = (text + '\n').encode('utf-8')
    if os.name != 'nt':
        fd = os.open(os.fspath(path), os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o644)
        try:
            os.write(fd, data)
        finally:
            os.close(fd)
        return
    h = _k32.CreateFileW(os.fspath(path), _FILE_APPEND_DATA, _SHARE_ALL, None, _OPEN_ALWAYS, _FILE_ATTRIBUTE_NORMAL,
                         None)
    if h == _INVALID or h is None:
        raise ctypes.WinError(ctypes.get_last_error(), f'CreateFileW {path}')
    try:
        n = wintypes.DWORD(0)
        if not _k32.WriteFile(h, data, len(data), ctypes.byref(n), None):
            raise ctypes.WinError(ctypes.get_last_error(), f'WriteFile {path}')
        if n.value != len(data):
            raise OSError(f'WriteFile {path}: wrote {n.value} of {len(data)} bytes')
    finally:
        _k32.CloseHandle(h)
