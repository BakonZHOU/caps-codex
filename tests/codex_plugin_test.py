"""Exercise plugin loading in an isolated CODEX_HOME, without a model call."""
import json
import os
import pathlib
import queue
import shutil
import subprocess
import threading
import time
import http.server

arrived=threading.Event();release=threading.Event()
class Mock(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        self.rfile.read(int(self.headers.get('Content-Length','0')))
        arrived.set();release.wait(15)
        self.send_response(500);self.end_headers()
    def log_message(self,*args):pass
httpd=http.server.ThreadingHTTPServer(('127.0.0.1',0),Mock)
threading.Thread(target=httpd.serve_forever,daemon=True).start()

ROOT=pathlib.Path(__file__).resolve().parent.parent
home=ROOT/'build/codex-test-home'
home.mkdir(parents=True,exist_ok=True)
env=os.environ.copy();env['CODEX_HOME']=str(home)
codex=shutil.which('codex');assert codex
subprocess.run([codex,'plugin','remove','caps-codex@caps-codex-local'],env=env,capture_output=True,timeout=20)
for args in [['plugin','marketplace','add',str(ROOT),'--json'],['plugin','add','caps-codex@caps-codex-local','--json']]:
    result=subprocess.run([codex]+args,env=env,capture_output=True,text=True,timeout=20)
    assert result.returncode==0,result.stderr
p=subprocess.Popen([codex,'app-server','--stdio','-c','model_providers.local-test.name="Local test"','-c',f'model_providers.local-test.base_url="http://127.0.0.1:{httpd.server_port}/v1"','-c','model_providers.local-test.wire_api="responses"'],env=env,stdin=subprocess.PIPE,
                   stdout=subprocess.PIPE,stderr=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
messages=queue.Queue();errors=[]
def receive():
    for line in p.stdout:
        try:messages.put(json.loads(line))
        except ValueError:pass
def stderr():
    for line in p.stderr:
        if len(errors)<100:errors.append(line.decode(errors='replace'))
threading.Thread(target=receive,daemon=True).start()
threading.Thread(target=stderr,daemon=True).start()
notifications=[]
def call(i,method,params):
    p.stdin.write((json.dumps({'id':i,'method':method,'params':params})+'\n').encode());p.stdin.flush()
    deadline=time.monotonic()+30
    while time.monotonic()<deadline:
        item=messages.get(timeout=max(.01,deadline-time.monotonic()))
        if item.get('id')==i:
            assert 'error' not in item,item
            return item['result']
        notifications.append(item)
    raise TimeoutError(method)
try:
    call(1,'initialize',{'clientInfo':{'name':'caps-plugin-test','version':'0.2.0'},'capabilities':{'experimentalApi':True}})
    p.stdin.write(b'{"method":"initialized","params":{}}\n');p.stdin.flush()
    loaded=call(2,'thread/start',{'cwd':str(ROOT),'ephemeral':True,'model':'gpt-5','modelProvider':'local-test','approvalPolicy':'never'})
    thread_id=loaded['thread']['id']
    call(20,'turn/start',{'threadId':thread_id,'input':[{'type':'text','text':'Local offline plugin test.','text_elements':[]}]})
    arrived.wait(5)
    hooks=call(3,'hooks/list',{'threadId':thread_id})
    servers=call(4,'mcpServerStatus/list',{'threadId':thread_id,'limit':100})
    (ROOT/'build/plugin-host-validation.json').write_text(json.dumps({'hooks':hooks,'servers':servers,'notifications':notifications,'stderr':errors},indent=2),encoding='utf-8')
    found=[h for entry in hooks.get('data',[]) for h in entry.get('hooks',[]) if 'caps-codex' in str(h.get('sourcePath',''))]
    print(json.dumps({'hook_count':len(found),'hooks':[{k:h.get(k) for k in ['handlerType','eventName','server','tool','trustStatus']} for h in found],
                      'servers':servers,'errors':errors[-3:]},indent=2))
    assert len(found)==7,found
    names=json.dumps(servers)
    assert 'set_state' in names and 'capsled' in names,servers
finally:
    release.set();httpd.shutdown()
    p.stdin.close()
    try:p.wait(timeout=6)
    except subprocess.TimeoutExpired:p.terminate();p.wait(timeout=5)
