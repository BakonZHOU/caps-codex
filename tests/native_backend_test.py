"""Real MCP/ATKACPI test with no G-Helper files available to the plugin."""
import ctypes
import json
import os
import pathlib
import queue
import subprocess
import tempfile
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = ROOT / 'plugin/native/CapsCodexPlugin.exe'
caps = ctypes.WinDLL('user32').GetKeyState(0x14) & 1

with tempfile.TemporaryDirectory(prefix='caps-native-') as directory:
    settings = pathlib.Path(directory) / 'CapsCodex/settings.ini'
    settings.parent.mkdir()
    settings.write_text('[lighting]\nmode=backlight\nbackend=auto\n', encoding='ascii')
    environment = os.environ.copy()
    environment['LOCALAPPDATA'] = directory
    environment['APPDATA'] = directory
    process = subprocess.Popen([str(EXE), '--mcp'], env=environment,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, creationflags=subprocess.CREATE_NO_WINDOW)
    replies = queue.Queue()
    def receive():
        for line in process.stdout:
            replies.put(json.loads(line))
    threading.Thread(target=receive, daemon=True).start()
    sequence = 0
    def call(method, params):
        global sequence
        sequence += 1
        message = {'jsonrpc': '2.0', 'id': sequence, 'method': method, 'params': params}
        process.stdin.write((json.dumps(message) + '\n').encode())
        process.stdin.flush()
        result = replies.get(timeout=5)
        assert result.get('id') == sequence and 'error' not in result, result
        return result['result']
    def state(value, turn='one'):
        return call('tools/call', {'name': 'set_state', 'arguments': {
            'session_id': 'native-regression', 'turn_id': turn, 'state': value}})
    def status():
        return call('tools/call', {'name': 'status', 'arguments': {}})['structuredContent']
    def until(predicate):
        deadline = time.monotonic() + 9
        while time.monotonic() < deadline:
            value = status()
            if predicate(value):
                return value
            time.sleep(.05)
        raise AssertionError(value)
    try:
        call('initialize', {'protocolVersion': '2024-11-05', 'capabilities': {},
                            'clientInfo': {'name': 'native-regression', 'version': '1'}})
        state('busy')
        active = until(lambda s: s['lighting_backend'] == 'asus_atkacpi' and s['brightness_writes'] > 0)
        assert active['brightness_ceiling'] in range(4), active
        state('ask')
        until(lambda s: s['mode'] == 'waiting')
        state('resume')
        time.sleep(1.6)
        assert status()['mode'] == 'waiting', 'Async question must keep double-flashing after the tool returns'
        state('busy', 'answer')
        until(lambda s: s['mode'] == 'busy')
        before = status()['brightness_writes']
        started = time.monotonic()
        state('done', 'answer')
        completed = until(lambda s: s['mode'] == 'idle')
        duration = time.monotonic() - started
        assert 5.8 <= duration <= 8, duration
        assert 20 <= completed['brightness_writes'] - before <= 21, (before, completed)
        assert ctypes.WinDLL('user32').GetKeyState(0x14) & 1 == caps
        # No client messages during this interval. Count completed I/O, including pipes.
        kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel.OpenProcess.argtypes = [ctypes.c_uint, ctypes.c_int, ctypes.c_uint]
        kernel.OpenProcess.restype = ctypes.c_void_p
        kernel.GetProcessTimes.argtypes = [ctypes.c_void_p] * 5
        kernel.GetProcessIoCounters.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        kernel.CloseHandle.argtypes = [ctypes.c_void_p]
        class IO(ctypes.Structure):
            _fields_ = [(name, ctypes.c_ulonglong) for name in ('read_ops', 'write_ops', 'other_ops', 'read_bytes', 'write_bytes', 'other_bytes')]
        handle = kernel.OpenProcess(0x410, False, process.pid)
        assert handle
        def sample():
            counters = IO()
            times = [ctypes.c_ulonglong() for _ in range(4)]
            assert kernel.GetProcessIoCounters(handle, ctypes.byref(counters))
            assert kernel.GetProcessTimes(handle, *[ctypes.byref(value) for value in times])
            return times[2].value + times[3].value, counters
        time.sleep(.1)
        first_cpu, first_io = sample()
        time.sleep(30)
        last_cpu, last_io = sample()
        kernel.CloseHandle(handle)
        delta = {name: getattr(last_io, name) - getattr(first_io, name) for name, _ in IO._fields_}
        assert all(value == 0 for value in delta.values()), delta
        assert list(pathlib.Path(directory).rglob('*')) == [settings.parent, settings], 'Plugin created unexpected runtime files'
        print(json.dumps({'result': 'PASS', 'backend': active['lighting_backend'],
                          'helper_files': False, 'completion_seconds': round(duration, 3),
                          'completion_writes': completed['brightness_writes'] - before,
                          'idle_cpu_ms_30s': (last_cpu - first_cpu) / 10000,
                          'idle_io_30s': delta, 'caps_state_preserved': True}, indent=2))
    finally:
        if process.poll() is None:
            process.stdin.close()
            process.wait(timeout=5)
        assert process.returncode == 0, process.returncode
        assert not process.stderr.read()
