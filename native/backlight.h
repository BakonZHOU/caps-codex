#pragma once
#include <hidsdi.h>
#include <hidpi.h>
#include <tlhelp32.h>
#include "native_brightness.h"
#include "via_brightness.h"

// Only the GA403 keyboard feature interface verified against G-Helper's log.
struct Backlight {
 NativeBrightness native;
 enum class Backend { Auto, GHelper, Asus, Via, Lenovo };
 Backend backend=Backend::Auto;
 bool useNative=false;
 HANDLE device=nullptr;
 HANDLE aura=nullptr;
 unsigned auraLength=0;
 BYTE originalAura[17]={};
 bool auraKnown=false, breathing=false;
 HMODULE hid=nullptr;
 decltype(&HidD_SetFeature) setFeature=nullptr;
 DWORD brightnessWrites=0;
 int baseline=0, last=0;
 bool dirty=false, attempted=false, enabled=false;
 wchar_t config[MAX_PATH]={}, log[MAX_PATH]={};
 char buffer[16384];
 tinyjson::Doc settings;
 struct Stamp {
  FILETIME time;
  DWORD size;
  bool valid;
  bool changed(const wchar_t* file) {
   WIN32_FILE_ATTRIBUTE_DATA data={};
   if(!GetFileAttributesExW(file,GetFileExInfoStandard,&data)){valid=false;return true;}
   if(valid&&size==data.nFileSizeLow&&CompareFileTime(&time,&data.ftLastWriteTime)==0)return false;
   time=data.ftLastWriteTime;size=data.nFileSizeLow;valid=true;
   return true;
  }
 } configStamp={}, logStamp={};
 int acLimit=0, batteryLimit=0, acTimeout=0, batteryTimeout=0, reported=0;
 bool configReady=false;

 bool helperRunning() {
  HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  if(processes==INVALID_HANDLE_VALUE)return false;
  PROCESSENTRY32W process={sizeof(process)};
  bool found=false;
  if(Process32FirstW(processes,&process))do {
   if(lstrcmpiW(process.szExeFile,L"GHelper.exe")==0){found=true;break;}
  }while(Process32NextW(processes,&process));
  CloseHandle(processes);return found;
 }

 bool path(wchar_t* out,const wchar_t* variable,const wchar_t* suffix) {
  DWORD n=GetEnvironmentVariableW(variable,out,MAX_PATH);
  if(!n||n>=MAX_PATH)return false;
  unsigned i=0;
  while(suffix[i]&&n<MAX_PATH-1)out[n++]=suffix[i++];
  out[n]=0;
  return !suffix[i];
 }
 int read(const wchar_t* file,bool tail=false) {
  if(!*file)return 0;
  HANDLE h=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(h==INVALID_HANDLE_VALUE)return 0;
  LARGE_INTEGER size={};
  DWORD n=0;
  if(GetFileSizeEx(h,&size)) {
   LARGE_INTEGER offset={};
   if(tail&&size.QuadPart>=sizeof(buffer))offset.QuadPart=size.QuadPart-sizeof(buffer)+1;
   if((tail||size.QuadPart<sizeof(buffer))&&SetFilePointerEx(h,offset,nullptr,FILE_BEGIN))
    if(!ReadFile(h,buffer,sizeof(buffer)-1,&n,nullptr))n=0;
  }
  CloseHandle(h);
  buffer[n]=0;
  return static_cast<int>(n);
 }
 void loadMode() {
  device=INVALID_HANDLE_VALUE;baseline=-1;last=-1;
  wchar_t file[MAX_PATH]={};
  enabled=false;
  if(path(file,L"LOCALAPPDATA",L"\\CapsCodex\\settings.ini")) {
   wchar_t value[32];
   GetPrivateProfileStringW(L"lighting",L"mode",L"caps",value,32,file);
   enabled=lstrcmpiW(value,L"backlight")==0;
   GetPrivateProfileStringW(L"lighting",L"backend",L"auto",value,32,file);
   if(lstrcmpiW(value,L"ghelper")==0)backend=Backend::GHelper;
   else if(lstrcmpiW(value,L"asus_acpi")==0)backend=Backend::Asus;
   else if(lstrcmpiW(value,L"via")==0)backend=Backend::Via;
   else if(lstrcmpiW(value,L"lenovo")==0)backend=Backend::Lenovo;
  }
  if(enabled) {
   useNative=backend==Backend::Asus||backend==Backend::Via||backend==Backend::Lenovo||(backend==Backend::Auto&&!helperRunning());
   path(config,L"APPDATA",L"\\GHelper\\config.json");
   path(log,L"APPDATA",L"\\GHelper\\log.txt");
  }
 }
 int number(const char* key,int fallback) const {
  int i=settings.field(0,key);
  if(i<0)return fallback;
  const auto&t=settings.tokens[i];
  int start=t.start, end=t.end;
  if(t.type==tinyjson::String){++start;--end;}
  else if(t.type!=tinyjson::Number)return fallback;
  if(end<=start||end-start>6)return fallback;
  int v=0;
  for(int p=start;p<end;++p){char c=settings.s[p];if(c<'0'||c>'9')return fallback;v=v*10+c-'0';}
  return v;
 }
 void readAura(int bytes) {
  constexpr char prefix[]="Aura 19B6: ";
  bool committed=false;
  for(int end=bytes;end>0;) {
   int start=end-1;
   while(start>0&&buffer[start-1]!='\n')--start;
   int contentEnd=end;
   while(contentEnd>start&&(buffer[contentEnd-1]=='\r'||buffer[contentEnd-1]=='\n'))--contentEnd;
   for(int i=start;i+int(sizeof(prefix))-1<contentEnd;++i) {
    unsigned j=0;
    while(prefix[j]&&buffer[i+j]==prefix[j])++j;
    if(prefix[j])continue;
    const char* report=buffer+i+j;
    int count=contentEnd-i-int(j);
    if(count==5&&report[3]=='B'&&report[4]=='4')committed=true;
    if(committed&&count==50&&report[3]=='B'&&report[4]=='3') {
     BYTE packet[17]={};
     for(unsigned k=0;k<17;++k) {
      int hi=tinyjson::Doc::hex(report[k*3]),lo=tinyjson::Doc::hex(report[k*3+1]);
      if(hi<0||lo<0||(k<16&&report[k*3+2]!='-'))return;
      packet[k]=static_cast<BYTE>((hi<<4)|lo);
     }
     if(packet[0]!=0x5d||packet[2]!=0)return;
     memcpy(originalAura,packet,sizeof(packet));
     auraKnown=true;
     return;
    }
    break;
   }
   end=start;
  }
 }
 int readBaseline() {
  if(configStamp.changed(config)) {
   int bytes=read(config);
   configReady=bytes&&settings.parse(buffer,bytes)&&settings.tokens[0].type==tinyjson::Object;
   if(!configReady){configStamp.valid=false;return -1;}
   configReady=!number("skip_aura",0)&&!number("backlight_ambient",0);
   acLimit=number("keyboard_brightness",-1);
   batteryLimit=number("keyboard_brightness_ac",-1);
   acTimeout=number("keyboard_ac_timeout",0);
   batteryTimeout=number("keyboard_timeout",60);
  }
  if(!configReady)return -1;
  SYSTEM_POWER_STATUS power={};
  if(!GetSystemPowerStatus(&power)||power.ACLineStatus==255)return -1;
  bool ac=power.ACLineStatus==1;
  int limit=ac?acLimit:batteryLimit;
  int timeout=ac?acTimeout:batteryTimeout;
  if(limit<0||limit>3)return -1;
  LASTINPUTINFO input={sizeof(input)};
  if(timeout>0&&(!GetLastInputInfo(&input)||(GetTickCount()-input.dwTime)/1000u>=static_cast<unsigned>(timeout)))return 0;

  // G-Helper logs successful brightness writes, including Fn and lid/timeout.
  // Take the lower of the persisted setting and the latest successful report.
  if(logStamp.changed(log)) {
   int bytes=read(log,true);
   readAura(bytes);
   reported=-1;
   constexpr char marker[]="19B6|63: 5A-BA-C5-C4-0";
   for(int i=bytes-static_cast<int>(sizeof(marker))-1;i>=0;--i) {
    unsigned j=0;
    while(marker[j]&&buffer[i+j]==marker[j])++j;
    if(marker[j])continue;
    char level=buffer[i+j], end=buffer[i+j+1];
    if(level>='0'&&level<='3'&&(end=='\r'||end=='\n')) {
     reported=level-'0';
     break;
    }
   }
   if(reported<0)logStamp.valid=false;
  }
  return reported<limit?reported:limit;
 }
 bool open() {
  attempted=true;
  hid=LoadLibraryW(L"hid.dll");
  HMODULE setup=LoadLibraryW(L"setupapi.dll");
  if(hid&&setup) {
   auto getDevs=(GetDevs)GetProcAddress(setup,"SetupDiGetClassDevsW");
   auto enumerate=(EnumInterfaces)GetProcAddress(setup,"SetupDiEnumDeviceInterfaces");
   auto detail=(GetDetail)GetProcAddress(setup,"SetupDiGetDeviceInterfaceDetailW");
   auto destroy=(DestroyList)GetProcAddress(setup,"SetupDiDestroyDeviceInfoList");
   auto guidFn=(decltype(&HidD_GetHidGuid))GetProcAddress(hid,"HidD_GetHidGuid");
   auto preparsed=(decltype(&HidD_GetPreparsedData))GetProcAddress(hid,"HidD_GetPreparsedData");
   auto freeData=(decltype(&HidD_FreePreparsedData))GetProcAddress(hid,"HidD_FreePreparsedData");
   auto caps=(decltype(&HidP_GetCaps))GetProcAddress(hid,"HidP_GetCaps");
   setFeature=(decltype(setFeature))GetProcAddress(hid,"HidD_SetFeature");
   if(getDevs&&enumerate&&detail&&destroy&&guidFn&&preparsed&&freeData&&caps&&setFeature) {
    GUID guid;guidFn(&guid);
    HDEVINFO list=getDevs(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(list!=INVALID_HANDLE_VALUE) {
     for(DWORD i=0;;++i) {
      SP_DEVICE_INTERFACE_DATA entry={sizeof(entry)};
      if(!enumerate(list,nullptr,&guid,i,&entry))break;
      DWORD size=0;detail(list,&entry,nullptr,0,&size,nullptr);
      if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||size>65536)continue;
      auto data=static_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(HeapAlloc(GetProcessHeap(),0,size));
      if(!data)break;
      data->cbSize=sizeof(*data);
      if(detail(list,&entry,data,size,nullptr,nullptr)) {
       bool brightness=contains(data->DevicePath,L"vid_0b05&pid_19b6&col05#");
       bool effect=contains(data->DevicePath,L"vid_0b05&pid_19b6&col06#");
       if(brightness||effect) {
        HANDLE h=CreateFileW(data->DevicePath,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h!=INVALID_HANDLE_VALUE) {
         PHIDP_PREPARSED_DATA p=nullptr;HIDP_CAPS c={};
         if(preparsed(h,&p)){caps(p,&c);freeData(p);}
         if(brightness&&c.UsagePage==0xff31&&c.Usage==0x76&&c.FeatureReportByteLength==63)device=h;
         else if(effect&&c.UsagePage==0xff31&&c.Usage==0x79&&c.OutputReportByteLength>=17&&c.OutputReportByteLength<=128) {
          aura=h;auraLength=c.OutputReportByteLength;
         }else CloseHandle(h);
        }
       }
      }
      HeapFree(GetProcessHeap(),0,data);
      if(device!=INVALID_HANDLE_VALUE&&aura)break;
     }
     destroy(list);
    }
   }
  }
  if(setup)FreeLibrary(setup);
  if(device==INVALID_HANDLE_VALUE&&hid){FreeLibrary(hid);hid=nullptr;}
  return device!=INVALID_HANDLE_VALUE;
 }
 bool write(int level) {
  BYTE report[63]={0x5a,0xba,0xc5,0xc4,static_cast<BYTE>(level)};
  if(device==INVALID_HANDLE_VALUE||!setFeature(device,report,sizeof(report)))return false;
  ++brightnessWrites;
  return true;
 }
 void refresh() {
  int current=readBaseline();
  if(current!=baseline){baseline=current;last=-1;}
 }
 bool outputAura(const BYTE* bytes,unsigned count) {
  if(!aura||count>auraLength)return false;
  BYTE report[128]={};memcpy(report,bytes,count);
  DWORD written=0;
  return WriteFile(aura,report,auraLength,&written,nullptr)&&written==auraLength;
 }
 bool applyAura(const BYTE* packet) {
  const BYTE set[]={0x5d,0xb5,0,0,0}, apply[]={0x5d,0xb4};
  return outputAura(packet,17)&&outputAura(set,sizeof(set))&&outputAura(apply,sizeof(apply));
 }
 bool startBreathing() {
  if(!auraKnown||!aura||baseline<=0)return false;
  BYTE packet[17];memcpy(packet,originalAura,sizeof(packet));
  if(packet[3]==1)return true; // The firmware is already breathing in the configured colors.
  if(packet[3]!=0&&packet[3]!=10)return false; // No fixed-color snapshot for other effects.
  if(!(packet[4]||packet[5]||packet[6]))return false;
  if(packet[4]!=packet[10]||packet[5]!=packet[11]||packet[6]!=packet[12])return false;
  packet[3]=1;packet[7]=0xe1;packet[9]=1;
  breathing=applyAura(packet);
  if(!breathing)applyAura(originalAura);
  return breathing;
 }
 void restoreAura() {
  if(breathing&&auraKnown&&applyAura(originalAura))breathing=false;
 }
 void stop() {
  native.close();
  if(dirty||breathing)refresh();
  restoreAura();
  if(dirty&&device!=INVALID_HANDLE_VALUE&&baseline>=0)write(baseline);
  if(device!=INVALID_HANDLE_VALUE)CloseHandle(device);
  if(aura)CloseHandle(aura);
  if(hid)FreeLibrary(hid);
  hid=nullptr;device=INVALID_HANDLE_VALUE;aura=nullptr;auraLength=0;
  last=-1;baseline=-1;dirty=false;attempted=false;breathing=false;auraKnown=false;
  configStamp.valid=false;logStamp.valid=false;
 }
 unsigned tick(Mode animation,unsigned step) {
  if(backend==Backend::Auto&&!useNative&&!attempted){
   refresh();
   if(baseline<0||!open())useNative=true;
  }
  if(useNative){
   if(!native.open(backend==Backend::Via?2:backend==Backend::Asus?1:backend==Backend::Lenovo?3:0))return 0;
   return native.tick(animation,step);
  }
  refresh();
  if(animation==Busy) {
   if(dirty&&baseline>=0&&write(baseline)){dirty=false;last=-1;}
   if(baseline>0&&!attempted)open();
   if(baseline<=0)restoreAura();
   else if(!breathing)startBreathing();
   return 500;
  }
  restoreAura();
  unsigned delay=animation==Waiting?(step%4==3?850:170):frame(animation,step).ms;
  if(baseline<=0)return delay;
  int target=frame(animation,step).on?0:baseline;
  if(!dirty&&target==baseline)return delay;
  if(!attempted)open();
  if(target!=last&&write(target)){last=target;dirty=target!=baseline;}
  return delay;
 }
};
