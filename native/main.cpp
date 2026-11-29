#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <setupapi.h>
#include <dbt.h>
#include <wtsapi32.h>
#include "core.h"
#include "json.h"
// No CRT, STL, exceptions, JSON library, shell UI, runtime files or network.
extern "C" void* __cdecl memset(void*,int,size_t);
extern "C" void* __cdecl memcpy(void*,const void*,size_t);
#pragma function(memset,memcpy)
extern "C" void* __cdecl memset(void*p,int v,size_t n){auto*b=(volatile unsigned char*)p;while(n--)*b++=(unsigned char)v;return p;}
extern "C" void* __cdecl memcpy(void*d,const void*s,size_t n){auto*a=(volatile unsigned char*)d;auto*b=(const volatile unsigned char*)s;while(n--)*a++=*b++;return d;}
using namespace caps;
const GUID KeyboardGuid={0x884b96c3,0x56ef,0x11d1,{0xbc,0x8c,0x00,0xa0,0xc9,0x14,0x05,0xdd}};
const DWORD QueryLeds=0xb0040,SetLeds=0xb0008;
enum {Animation=1,SyncKeys=2,Reconnect=3};
struct Indicators {USHORT unit,flags;};
struct Shared {DWORD magic;Engine engine;DWORD leader,devices,error,writes;bool capsOn,ledOn;DWORD lightingBackend,brightnessWrites;int brightnessCeiling;};
Shared*shared;HANDLE stateMutex,leaderMutex,changed,stopping,mapping;DWORD pid;HWND window;
struct Device {HANDLE handle;};Device devices[32];unsigned deviceCount;
bool lightKnown,lastLight,rawEnabled,locked;Mode mode=Idle;unsigned phase;DWORD writes,lastError;
HDEVNOTIFY deviceNotice;
HMODULE setupModule,wtsModule;
typedef HDEVINFO(WINAPI*GetDevs)(const GUID*,PCWSTR,HWND,DWORD);
typedef BOOL(WINAPI*EnumInterfaces)(HDEVINFO,PSP_DEVINFO_DATA,const GUID*,DWORD,PSP_DEVICE_INTERFACE_DATA);
typedef BOOL(WINAPI*GetDetail)(HDEVINFO,PSP_DEVICE_INTERFACE_DATA,PSP_DEVICE_INTERFACE_DETAIL_DATA_W,DWORD,PDWORD,PSP_DEVINFO_DATA);
typedef BOOL(WINAPI*GetId)(HDEVINFO,PSP_DEVINFO_DATA,PWSTR,DWORD,PDWORD);
typedef BOOL(WINAPI*DestroyList)(HDEVINFO);
typedef BOOL(WINAPI*WtsRegister)(HWND,DWORD);
typedef BOOL(WINAPI*WtsUnregister)(HWND);
bool lockState(){DWORD r=WaitForSingleObject(stateMutex,2000);return r==WAIT_OBJECT_0||r==WAIT_ABANDONED;}
void unlockState(){ReleaseMutex(stateMutex);}
unsigned length(const char*s){unsigned n=0;while(s[n])++n;return n;}
bool contains(const wchar_t*s,const wchar_t*part){for(;*s;++s){unsigned i=0;while(part[i]&&s[i]==part[i])++i;if(!part[i])return true;}return false;}
#include "backlight.h"
constinit Backlight backlight{};
void raw(bool enable){if(rawEnabled==enable)return;RAWINPUTDEVICE r={1,6,enable?DWORD(RIDEV_INPUTSINK):DWORD(RIDEV_REMOVE),enable?window:nullptr};if(RegisterRawInputDevices(&r,1,sizeof(r)))rawEnabled=enable;}
bool capsOn(){return (GetKeyState(VK_CAPITAL)&1)!=0;}
void publish(){if(lockState()){shared->leader=pid;shared->devices=deviceCount;shared->error=backlight.useNative?backlight.native.error:lastError;shared->writes=writes;shared->capsOn=capsOn();shared->ledOn=lastLight;
 shared->lightingBackend=backlight.enabled?(backlight.useNative?(backlight.native.protocol==NativeBrightness::Protocol::AsusAcpi?2:backlight.native.protocol==NativeBrightness::Protocol::Via?3:backlight.native.protocol==NativeBrightness::Protocol::LenovoWhite?5:backlight.native.protocol==NativeBrightness::Protocol::LenovoSpectrum?6:4):1):0;
 shared->brightnessWrites=backlight.useNative?backlight.native.writeCount:backlight.brightnessWrites;
 shared->brightnessCeiling=backlight.useNative?backlight.native.ownership.ceiling:backlight.baseline;
 unlockState();}}
void closeDevices(){for(unsigned i=0;i<deviceCount;++i)CloseHandle(devices[i].handle);deviceCount=0;lightKnown=false;}
void writeLight(bool on,bool force=false){
 on=on||capsOn();if(!force&&lightKnown&&on==lastLight)return;
 for(unsigned i=0;i<deviceCount;){Indicators value={};DWORD n=0;HANDLE h=devices[i].handle;
  bool ok=DeviceIoControl(h,QueryLeds,nullptr,0,&value,sizeof(value),&n,nullptr)&&n>=sizeof(value);
  if(ok){value.flags=(value.flags&~USHORT(4))|(on?4:0);ok=DeviceIoControl(h,SetLeds,&value,sizeof(value),nullptr,0,&n,nullptr)!=FALSE;}
  if(ok){++writes;++i;}else{lastError=GetLastError();CloseHandle(h);devices[i]=devices[--deviceCount];}
 }lastLight=on;lightKnown=deviceCount!=0;
}
void openDevices(){
 closeDevices();lastError=0;
 setupModule=LoadLibraryW(L"setupapi.dll");if(!setupModule){lastError=GetLastError();return;}
 auto getDevs=(GetDevs)GetProcAddress(setupModule,"SetupDiGetClassDevsW");auto enumerate=(EnumInterfaces)GetProcAddress(setupModule,"SetupDiEnumDeviceInterfaces");auto detail=(GetDetail)GetProcAddress(setupModule,"SetupDiGetDeviceInterfaceDetailW");auto getId=(GetId)GetProcAddress(setupModule,"SetupDiGetDeviceInstanceIdW");auto destroy=(DestroyList)GetProcAddress(setupModule,"SetupDiDestroyDeviceInfoList");
 if(getDevs&&enumerate&&detail&&getId&&destroy){
  HDEVINFO list=getDevs(&KeyboardGuid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
  if(list!=INVALID_HANDLE_VALUE){for(DWORD i=0;deviceCount<32;++i){SP_DEVICE_INTERFACE_DATA d={sizeof(d)};if(!enumerate(list,nullptr,&KeyboardGuid,i,&d))break;
    DWORD n=0;detail(list,&d,nullptr,0,&n,nullptr);if(n<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||n>65536)continue;
    auto b=(SP_DEVICE_INTERFACE_DETAIL_DATA_W*)HeapAlloc(GetProcessHeap(),0,n);if(!b)break;b->cbSize=sizeof(*b);SP_DEVINFO_DATA info={sizeof(info)};
    if(detail(list,&d,b,n,nullptr,&info)){wchar_t id[512];bool physical=getId(list,&info,id,512,nullptr)&&!contains(id,L"HID_DEVICE_SYSTEM_VHF")&&!contains(id,L"TERMINPUT")&&!contains(id,L"RDP_KBD");
     if(physical){HANDLE h=CreateFileW(b->DevicePath,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);if(h!=INVALID_HANDLE_VALUE){Indicators leds={};DWORD got=0;if(DeviceIoControl(h,QueryLeds,nullptr,0,&leds,sizeof(leds),&got,nullptr)&&got>=sizeof(leds))devices[deviceCount++].handle=h;else CloseHandle(h);}}
    }HeapFree(GetProcessHeap(),0,b);
   }destroy(list);
  }else lastError=GetLastError();
 }else lastError=ERROR_PROC_NOT_FOUND;
 FreeLibrary(setupModule);setupModule=nullptr;
 if(!deviceCount&&!lastError)lastError=ERROR_DEVICE_NOT_CONNECTED;
}
Mode sharedMode(){Mode m=Idle;if(lockState()){shared->engine.expireQuestions(GetTickCount64());m=shared->engine.mode();unlockState();}return m;}
void render(bool restart=false){
 Mode next=sharedMode();if(restart||next!=mode){KillTimer(window,Animation);phase=0;mode=next;}
 if(mode==Waiting&&phase>=4){
  if(lockState()){if(shared->engine.pendingQuestions)--shared->engine.pendingQuestions;unlockState();}
  mode=sharedMode();phase=0;
 }
 if(mode==Done&&phase>=CompletionFrames){if(lockState()){shared->engine.finishCompletion();unlockState();}mode=sharedMode();phase=0;}
 if(mode==Idle||locked){KillTimer(window,Animation);KillTimer(window,SyncKeys);KillTimer(window,Reconnect);backlight.stop();raw(false);if(deviceCount)writeLight(false);closeDevices();publish();return;}
 if(backlight.enabled){
  unsigned delay=backlight.tick(mode,phase);
  if(delay)SetTimer(window,Animation,delay,nullptr);
  publish();
  return;
 }
 if(!deviceCount)openDevices();raw(deviceCount!=0);
 if(capsOn()){
  KillTimer(window,Animation);writeLight(false);if(mode==Done){if(lockState()){shared->engine.pendingCompletions=0;shared->engine.pendingQuestions=0;unlockState();}render(true);return;}
  if(mode==Waiting&&deviceCount)SetTimer(window,Animation,500,nullptr);
 }else if(deviceCount){auto f=frame(mode,phase);writeLight(f.on);if(deviceCount)SetTimer(window,Animation,f.ms,nullptr);}
 publish();
}
LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
  case WM_TIMER:if(wp==Animation){KillTimer(w,Animation);++phase;render();}else if(wp==SyncKeys){KillTimer(w,SyncKeys);lightKnown=false;render(true);}else if(wp==Reconnect){KillTimer(w,Reconnect);backlight.stop();if(deviceCount)writeLight(false,true);closeDevices();render(true);}return 0;
  case WM_INPUT:{RAWINPUT r={};UINT n=sizeof(r);if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,&r,&n,sizeof(RAWINPUTHEADER))!=(UINT)-1&&r.header.dwType==RIM_TYPEKEYBOARD){USHORT k=r.data.keyboard.VKey;if(k==VK_CAPITAL||k==VK_NUMLOCK||k==VK_SCROLL)SetTimer(w,SyncKeys,30,nullptr);}return DefWindowProcW(w,msg,wp,lp);}
  case WM_DEVICECHANGE:if(mode!=Idle&&!locked)SetTimer(w,Reconnect,500,nullptr);return 0;
  case WM_WTSSESSION_CHANGE:if(wp==WTS_SESSION_LOCK||wp==WTS_SESSION_LOGOFF){locked=true;render(true);}else if(wp==WTS_SESSION_UNLOCK||wp==WTS_SESSION_LOGON){locked=false;render(true);}return 0;
  case WM_POWERBROADCAST:if(wp==PBT_APMSUSPEND){locked=true;render(true);}else if(wp==PBT_APMRESUMEAUTOMATIC||wp==PBT_APMRESUMESUSPEND){locked=false;render(true);}return TRUE;
  case WM_CLOSE:SetEvent(stopping);return 0;
  case WM_QUERYENDSESSION:return TRUE;
  case WM_ENDSESSION:if(wp)SetEvent(stopping);return 0;
 }return DefWindowProcW(w,msg,wp,lp);
}
void lead(){
 backlight.loadMode();
 WNDCLASSW wc={};wc.lpfnWndProc=windowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"CapsCodex.Native.Plugin.2";RegisterClassW(&wc);
 window=CreateWindowExW(0,wc.lpszClassName,L"CapsCodex",WS_OVERLAPPED,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);if(!window)return;
 DEV_BROADCAST_DEVICEINTERFACE_W notice={};notice.dbcc_size=sizeof(notice);notice.dbcc_devicetype=DBT_DEVTYP_DEVICEINTERFACE;notice.dbcc_classguid=KeyboardGuid;deviceNotice=RegisterDeviceNotificationW(window,&notice,DEVICE_NOTIFY_WINDOW_HANDLE);
 wtsModule=LoadLibraryW(L"wtsapi32.dll");if(wtsModule){auto reg=(WtsRegister)GetProcAddress(wtsModule,"WTSRegisterSessionNotification");if(reg)reg(window,NOTIFY_FOR_THIS_SESSION);}
 render(true);HANDLE events[]={stopping,changed};bool running=true;
 while(running){DWORD result=MsgWaitForMultipleObjectsEx(2,events,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
  if(result==WAIT_OBJECT_0||result==WAIT_FAILED)break;
  if(result==WAIT_OBJECT_0+1){if(sharedMode()!=mode)render(true);continue;}
  MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message==WM_QUIT){running=false;break;}TranslateMessage(&m);DispatchMessageW(&m);}
 }
 backlight.stop();raw(false);KillTimer(window,Animation);KillTimer(window,SyncKeys);KillTimer(window,Reconnect);if(deviceCount)writeLight(false,true);closeDevices();publish();
 if(deviceNotice)UnregisterDeviceNotification(deviceNotice);if(wtsModule){auto unreg=(WtsUnregister)GetProcAddress(wtsModule,"WTSUnRegisterSessionNotification");if(unreg)unreg(window);FreeLibrary(wtsModule);wtsModule=nullptr;}
 DestroyWindow(window);window=nullptr;if(lockState()){shared->leader=0;shared->devices=0;unlockState();}
}
bool initShared(){
 wchar_t user[256];DWORD n=256;if(!GetUserNameW(user,&n))return false;wchar_t key[384];
 wsprintfW(key,L"Local\\CapsCodex.7.StateMutex.%s",user);stateMutex=CreateMutexW(nullptr,FALSE,key);if(!stateMutex)return false;
 wsprintfW(key,L"Local\\CapsCodex.7.Leader.%s",user);leaderMutex=CreateMutexW(nullptr,FALSE,key);
 wsprintfW(key,L"Local\\CapsCodex.7.Changed.%s",user);changed=CreateEventW(nullptr,FALSE,FALSE,key);
 wsprintfW(key,L"Local\\CapsCodex.7.Memory.%s",user);mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),key);
 if(!leaderMutex||!changed||!mapping)return false;shared=(Shared*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared));if(!shared||!lockState())return false;
 if(shared->magic!=0x43415037){memset(shared,0,sizeof(Shared));shared->magic=0x43415037;}unlockState();return true;
}
bool event(Event e,const char*session,const char*turn){
 if(!session[0]||!lockState())return false;
 Mode previous=shared->engine.mode();
 // Prune crashed clients on actual events, without a liveness polling timer.
 if(e==Begin||e==Cancel)for(auto&t:shared->engine.tasks)if(t.mode!=Idle&&t.owner&&t.owner!=pid){HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,t.owner);if(h){if(WaitForSingleObject(h,0)==WAIT_OBJECT_0)t.mode=Idle;CloseHandle(h);}else if(GetLastError()==ERROR_INVALID_PARAMETER)t.mode=Idle;}
 bool applied=shared->engine.apply(e,session,turn,pid,GetTickCount64());
  if(e==Wait&&applied&&shared->engine.pendingQuestions<128)++shared->engine.pendingQuestions;
  bool different=previous!=shared->engine.mode();unlockState();if(different)SetEvent(changed);return true;
}
struct Buffer {char data[4096];unsigned n;bool add(const char*s){while(*s){if(n+1>=sizeof(data))return false;data[n++]=*s++;}data[n]=0;return true;}bool raw(const char*s,unsigned count){if(n+count>=sizeof(data))return false;for(unsigned i=0;i<count;++i)data[n++]=s[i];data[n]=0;return true;}};
void writeOutput(const char*s,unsigned n){HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);while(n){DWORD written=0;if(!WriteFile(out,s,n,&written,nullptr)||!written)return;s+=written;n-=written;}}
tinyjson::Doc doc;Buffer response;char line[65536];
void reply(int id,const char*result,const char*error=nullptr){response.n=0;response.add("{\"jsonrpc\":\"2.0\",\"id\":");if(id>=0&&doc.tokens[id].end-doc.tokens[id].start<256)response.raw(doc.s+doc.tokens[id].start,doc.tokens[id].end-doc.tokens[id].start);else response.add("null");response.add(error?",\"error\":":",\"result\":");response.add(error?error:result);response.add("}\n");writeOutput(response.data,response.n);}
void status(char*out){
 DWORD owner=0,count=0,error=0,total=0,backend=0,brightnessCount=0;
 int ceiling=-1;bool cap=false,led=false;Mode current=Idle;
 if(lockState()){
  owner=shared->leader;count=shared->devices;error=shared->error;total=shared->writes;
  cap=shared->capsOn;led=shared->ledOn;current=shared->engine.mode();
  backend=shared->lightingBackend;brightnessCount=shared->brightnessWrites;ceiling=shared->brightnessCeiling;
  unlockState();
 }
 const char*selected=backend==0?"caps":backend==1?"ghelper":backend==2?"asus_atkacpi":backend==3?"via_qmk":backend==5?"lenovo_white":backend==6?"lenovo_spectrum":"native_idle_or_unsupported";
 wsprintfA(out,"{\"version\":\"0.3.1\",\"leader_pid\":%lu,\"mode\":\"%s\",\"connected_devices\":%lu,\"last_write_error\":%lu,\"led_writes\":%lu,\"caps_lock\":%s,\"led_on\":%s,\"lighting_backend\":\"%s\",\"brightness_ceiling\":%d,\"brightness_writes\":%lu,\"tray_icon\":false,\"disk_logging\":false}",owner,name(current),count,error,total,cap?"true":"false",led?"true":"false",selected,ceiling,brightnessCount);
}
const char*tools="{\"tools\":[{\"name\":\"set_state\",\"description\":\"Internal lifecycle LED update. Changes only keyboard indicator LEDs, never Caps Lock input state.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"state\":{\"type\":\"string\",\"enum\":[\"busy\",\"resume\",\"wait\",\"ask\",\"done\",\"cancel\"]},\"session_id\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":159},\"turn_id\":{\"type\":\"string\",\"maxLength\":159}},\"required\":[\"state\",\"session_id\"],\"additionalProperties\":false}},{\"name\":\"status\",\"description\":\"Read LED controller diagnostics without changing input state.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false},\"annotations\":{\"readOnlyHint\":true}}]}";
void request(int size){
 if(!doc.parse(line,size)||doc.tokens[0].type!=tinyjson::Object){reply(-1,nullptr,"{\"code\":-32700,\"message\":\"Invalid JSON\"}");return;}
 int id=doc.field(0,"id"),method=doc.field(0,"method"),params=doc.field(0,"params");
 if(id<0)return; // Notifications, including initialized/cancelled, never get responses.
 if((doc.tokens[id].type!=tinyjson::Number&&doc.tokens[id].type!=tinyjson::String&&doc.tokens[id].type!=tinyjson::Null)||!doc.is(doc.field(0,"jsonrpc"),"2.0")||method<0||doc.tokens[id].end-doc.tokens[id].start>=256){reply(-1,nullptr,"{\"code\":-32600,\"message\":\"Invalid request\"}");return;}
 if(doc.is(method,"initialize")){reply(id,"{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"caps-codex-native\",\"version\":\"0.3.1\"}}");return;}
 if(doc.is(method,"ping")){reply(id,"{}");return;}
 if(doc.is(method,"tools/list")){reply(id,tools);return;}
 if(doc.is(method,"resources/list")){reply(id,"{\"resources\":[]}");return;}
 if(doc.is(method,"resources/templates/list")){reply(id,"{\"resourceTemplates\":[]}");return;}
 if(doc.is(method,"tools/call")){
  int tool=doc.field(params,"name");
  if(doc.is(tool,"status")){char snapshot[768];status(snapshot);response.n=0;response.add("{\"content\":[],\"structuredContent\":");response.add(snapshot);response.add("}");char result[1024];copy(result,sizeof(result),response.data);reply(id,result);return;}
  if(doc.is(tool,"set_state")){
   int args=doc.field(params,"arguments");char state[24],session[160],turn[160]={};int turnToken=doc.field(args,"turn_id");
   if(!doc.decode(doc.field(args,"state"),state,sizeof(state))||!doc.decode(doc.field(args,"session_id"),session,sizeof(session))||(turnToken>=0&&doc.tokens[turnToken].type!=tinyjson::Null&&!doc.decode(turnToken,turn,sizeof(turn)))){reply(id,nullptr,"{\"code\":-32602,\"message\":\"Invalid state arguments\"}");return;}
   Event e;if(equal(state,"busy"))e=Begin;else if(equal(state,"resume"))e=Resume;else if(equal(state,"wait"))e=Wait;else if(equal(state,"ask"))e=Ask;else if(equal(state,"done"))e=Complete;else if(equal(state,"cancel"))e=Cancel;else {reply(id,nullptr,"{\"code\":-32602,\"message\":\"Unknown state\"}");return;}
   if(!event(e,session,turn)){reply(id,nullptr,"{\"code\":-32602,\"message\":\"Invalid session\"}");return;}reply(id,"{\"content\":[]}");return;
  }reply(id,nullptr,"{\"code\":-32602,\"message\":\"Unknown tool\"}");return;
 }reply(id,nullptr,"{\"code\":-32601,\"message\":\"Method not found\"}");
}
DWORD WINAPI readRequests(void*){
 char block[2048];DWORD received=0;unsigned used=0;bool overflow=false;
 while(ReadFile(GetStdHandle(STD_INPUT_HANDLE),block,sizeof(block),&received,nullptr)&&received){for(DWORD i=0;i<received;++i){if(block[i]=='\n'){if(overflow)reply(-1,nullptr,"{\"code\":-32700,\"message\":\"Request too large\"}");else if(used)request((int)used);used=0;overflow=false;}else if(used+1<sizeof(line))line[used++]=block[i];else overflow=true;}}
 if(lockState()){shared->engine.detach(pid);unlockState();SetEvent(changed);}SetEvent(stopping);return 0;
}
extern "C" void WINAPI run(){
 const wchar_t*cmd=GetCommandLineW();
 if(contains(cmd,L"--check-native-backlight")||contains(cmd,L"--preview-native-backlight")){
  NativeBrightness& controller=backlight.native;
  bool previewNative=contains(cmd,L"--preview-native-backlight");
  bool found=controller.open(contains(cmd,L"--via")?2:0);
  int original=found?controller.ownership.ceiling:-1;
  DWORD questions=0,completions=0;int restored=-1;
  if(previewNative&&found&&original>0){
   for(unsigned i=0;i<24;++i)Sleep(controller.tick(Busy,i));
   controller.write(controller.ownership.ceiling);
   DWORD before=controller.writeCount;
   for(unsigned i=0;i<8;++i)Sleep(controller.tick(Waiting,i));
   questions=controller.writeCount-before;
   before=controller.writeCount;
   for(unsigned i=0;i<CompletionFrames;++i)Sleep(controller.tick(Done,i));
   completions=controller.writeCount-before;
  }
  if(found){
   int current=controller.readCurrent();
   if(controller.ownership.restore(current)&&current!=controller.ownership.ceiling)controller.write(controller.ownership.ceiling);
   restored=controller.readCurrent();
  }
  char report[320];
  int bytes=wsprintfA(report,"{\"backend\":\"%s\",\"available\":%s,\"original_brightness\":%d,\"restored_brightness\":%d,\"question_writes\":%lu,\"completion_writes\":%lu}\n",controller.name(),found?"true":"false",original,restored,questions,completions);
  controller.close();writeOutput(report,static_cast<unsigned>(bytes));
  ExitProcess(found&&original>=0&&restored==original&&(!previewNative||(questions==8&&completions==20))?0:2);
 }
 bool preview=contains(cmd,L"--preview-backlight");
 if(preview||contains(cmd,L"--check-backlight")){
  backlight.loadMode();
  if(!backlight.enabled){
   backlight.path(backlight.config,L"APPDATA",L"\\GHelper\\config.json");
   backlight.path(backlight.log,L"APPDATA",L"\\GHelper\\log.txt");
  }
  int level=backlight.readBaseline();bool found=backlight.open();
  bool firmware=false, restored=false;
  DWORD questionWrites=0, completionWrites=0;
  if(preview&&found&&level>0){
   backlight.baseline=level;backlight.attempted=true;
   firmware=backlight.startBreathing();
   if(firmware)Sleep(3500);
   backlight.refresh();backlight.restoreAura();
   restored=!backlight.breathing;
   DWORD before=backlight.brightnessWrites;
   for(unsigned i=0;i<4;++i)Sleep(backlight.tick(Waiting,i));
   questionWrites=backlight.brightnessWrites-before;
   before=backlight.brightnessWrites;
   for(unsigned i=0;i<CompletionFrames;++i)Sleep(backlight.tick(Done,i));
   completionWrites=backlight.brightnessWrites-before;
  }
  char result[256];
  int n=wsprintfA(result,"{\"device\":%s,\"brightness_ceiling\":%d,\"firmware_breathing\":%s,\"aura_restored\":%s,\"question_writes\":%lu,\"completion_writes\":%lu}\n",found?"true":"false",level,firmware?"true":"false",restored?"true":"false",questionWrites,completionWrites);
  if(n>0)writeOutput(result,static_cast<unsigned>(n));
  backlight.stop();
  ExitProcess(found&&level>=0&&(!preview||(firmware&&restored&&questionWrites==4&&completionWrites==20))?0:2);
 }
 pid=GetCurrentProcessId();if(!initShared())ExitProcess(1);
 if(contains(cmd,L"--status")){char b[768];status(b);writeOutput(b,length(b));writeOutput("\n",1);ExitProcess(0);}
 stopping=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!stopping)ExitProcess(1);HANDLE reader=CreateThread(nullptr,0,readRequests,nullptr,0,nullptr);if(!reader)ExitProcess(1);
 HANDLE wait[]={stopping,leaderMutex};for(;;){DWORD r=WaitForMultipleObjects(2,wait,FALSE,INFINITE);if(r==WAIT_OBJECT_0||r==WAIT_FAILED)break;if(r==WAIT_OBJECT_0+1||r==WAIT_ABANDONED_0+1){if(WaitForSingleObject(stopping,0)!=WAIT_OBJECT_0)lead();ReleaseMutex(leaderMutex);}}
 WaitForSingleObject(reader,1000);CloseHandle(reader);UnmapViewOfFile(shared);CloseHandle(mapping);CloseHandle(changed);CloseHandle(stateMutex);CloseHandle(leaderMutex);CloseHandle(stopping);ExitProcess(0);
}
