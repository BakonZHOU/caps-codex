"""Native MCP + physical LED integration; never synthesizes keyboard input."""
import ctypes
import json
import pathlib
import queue
import subprocess
import threading
import time

ROOT=pathlib.Path(__file__).resolve().parent.parent
EXE=ROOT/'plugin/native/CapsCodexPlugin.exe'
user32=ctypes.WinDLL('user32')
initial_caps=user32.GetKeyState(0x14)&1

class Client:
    def __init__(self):
        self.p=subprocess.Popen([str(EXE),'--mcp'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
        self.q=queue.Queue();self.next_id=0
        def read():
            for line in self.p.stdout:
                self.q.put(json.loads(line))
        threading.Thread(target=read,daemon=True).start()
        init=self.call('initialize',{'protocolVersion':'2024-11-05','clientInfo':{'name':'test','version':'1'},'capabilities':{}})
        assert init['serverInfo']['version']=='0.2.0',init
        self.p.stdin.write(b'{"jsonrpc":"2.0","method":"notifications/initialized"}\n');self.p.stdin.flush()
    def call(self,method,params=None):
        self.next_id+=1
        self.p.stdin.write((json.dumps({'jsonrpc':'2.0','id':self.next_id,'method':method,'params':params or {}})+'\n').encode());self.p.stdin.flush()
        value=self.q.get(timeout=5)
        assert value['id']==self.next_id,value
        assert 'error' not in value,value
        return value['result']
    def state(self,state,session='test',turn='one'):
        result=self.call('tools/call',{'name':'set_state','arguments':{'state':state,'session_id':session,'turn_id':turn}})
        assert result=={'content':[]},result
    def status(self):
        return self.call('tools/call',{'name':'status','arguments':{}})['structuredContent']
    def until(self,predicate):
        deadline=time.monotonic()+5
        while time.monotonic()<deadline:
            value=self.status()
            if predicate(value):return value
            time.sleep(.025)
        raise AssertionError(value)
    def close(self):
        if self.p.poll() is None:
            self.p.stdin.close();self.p.wait(timeout=5)
        assert self.p.returncode==0,self.p.returncode
        assert not self.p.stderr.read()

clients=[]
try:
    a=Client();clients.append(a)
    assert len(a.call('tools/list')['tools'])==2
    a.until(lambda s:s['leader_pid']==a.p.pid)
    a.state('busy');busy=a.until(lambda s:s['mode']=='busy' and s['connected_devices']>0)
    assert busy['caps_lock']==bool(initial_caps),busy
    a.state('wait');a.until(lambda s:s['mode']=='waiting')
    b=Client();clients.append(b)
    b.state('busy','other','two');assert b.status()['mode']=='waiting'
    a.state('resume');a.until(lambda s:s['mode']=='busy')
    a.state('done')
    if not initial_caps:
        partial=b.until(lambda s:s['mode']=='done' and not s['led_on'])
        resumed=b.until(lambda s:s['mode']=='busy' and s['led_on'])
        assert resumed['led_writes']-partial['led_writes']==11,(partial,resumed)
    else:
        b.until(lambda s:s['mode']=='busy')
    # The original LED owner disconnects; the existing follower takes over.
    a.close();a=None
    promoted=b.until(lambda s:s['leader_pid']==b.p.pid and s['connected_devices']>0)
    assert promoted['mode']=='busy',promoted
    b.state('busy','other','new')
    b.state('done','other','two');assert b.status()['mode']=='busy'
    b.state('done','other','new')
    if not initial_caps:
        before=b.until(lambda s:s['mode']=='done' and not s['led_on'] and s['connected_devices']>0)
        final=b.until(lambda s:s['mode']=='idle' and s['connected_devices']==0)
        assert final['led_writes']-before['led_writes']==10,(before,final)
        assert not final['led_on'],final
    else:
        final=b.until(lambda s:s['mode']=='idle')
    b.state('resume','other','new');assert b.status()['mode']=='idle'
    # Invalid syntax, wrong types, invalid UTF-8, nesting/size limits must not crash.
    for payload in [b'{bad',b'[]',b'{"x":"\xff"}',b'['*30+b'0'+b']'*30,b' '*70000]:
        b.p.stdin.write(payload+b'\n');b.p.stdin.flush()
        error=b.q.get(timeout=5);assert error.get('error'),error
    b.call('ping')
    assert user32.GetKeyState(0x14)&1==initial_caps
    # Sample the idle process without querying it during the sample.
    kernel=ctypes.WinDLL('kernel32',use_last_error=True)
    kernel.OpenProcess.restype=ctypes.c_void_p
    handle=kernel.OpenProcess(0x410,False,b.p.pid)
    class Counters(ctypes.Structure):
        _fields_=[('cb',ctypes.c_ulong),('PageFaultCount',ctypes.c_ulong)]+[(n,ctypes.c_size_t) for n in ['PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage','PrivateUsage']]
    psapi=ctypes.WinDLL('psapi')
    psapi.GetProcessMemoryInfo.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_ulong]
    kernel.GetProcessTimes.argtypes=[ctypes.c_void_p]+[ctypes.c_void_p]*4
    kernel.CloseHandle.argtypes=[ctypes.c_void_p]
    class IO(ctypes.Structure):
        _fields_=[(n,ctypes.c_ulonglong) for n in ['ReadOperationCount','WriteOperationCount','OtherOperationCount','ReadTransferCount','WriteTransferCount','OtherTransferCount']]
    kernel.GetProcessIoCounters.argtypes=[ctypes.c_void_p,ctypes.c_void_p]
    def io():
        value=IO();assert kernel.GetProcessIoCounters(handle,ctypes.byref(value));return value
    def cpu():
        values=[ctypes.c_ulonglong() for _ in range(4)]
        assert kernel.GetProcessTimes(handle,*[ctypes.byref(v) for v in values])
        return values[2].value+values[3].value
    c=Counters();c.cb=ctypes.sizeof(c);assert psapi.GetProcessMemoryInfo(handle,ctypes.byref(c),c.cb)
    first=io();start=cpu();time.sleep(30);elapsed=(cpu()-start)/10000;last=io()
    delta={n:getattr(last,n)-getattr(first,n) for n,_ in IO._fields_}
    assert delta['ReadOperationCount']==0 and delta['WriteOperationCount']==0,delta
    assert delta['ReadTransferCount']==0 and delta['WriteTransferCount']==0,delta
    kernel.CloseHandle(handle)
    print(json.dumps({'result':'PASS','exe_bytes':EXE.stat().st_size,'working_set_bytes':c.WorkingSetSize,
                      'private_bytes':c.PrivateUsage,'idle_cpu_ms_over_30s':elapsed,'idle_io_delta':delta,
                      'caps_before':initial_caps,'caps_after':user32.GetKeyState(0x14)&1,
                      'checks':['MCP handshake/tools','real standard keyboard interface','shared owner',
                                'owner handover on EOF','concurrent priorities','stale turns',
                                'early completion overlay then resume','five complete LED cycles','hardware closed when idle','bounded malformed input',
                                'no disk status file','normal EOF process exit']},indent=2))
finally:
    for c in clients:
        if c.p.poll() is None:
            c.close()
