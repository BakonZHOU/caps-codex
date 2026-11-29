#pragma once
#include <hidsdi.h>
#include <hidpi.h>
#include "brightness_policy.h"

struct NativeBrightness {
 enum class Protocol { None, AsusAcpi, Via, LenovoWhite, LenovoSpectrum };
 Protocol protocol=Protocol::None;
 HANDLE device=nullptr, readEvent=nullptr, writeEvent=nullptr;
 brightness::Ownership ownership={};
 BYTE channel=0;
 DWORD error=0, writeCount=0;
 bool attempted=false;
 DWORD lenovoGuard=0;
 HMODULE hidModule=nullptr;
 decltype(&HidD_SetFeature) hidSet=nullptr;
 decltype(&HidD_GetFeature) hidGet=nullptr;

 const char* name()const {
  switch(protocol){case Protocol::AsusAcpi:return "asus_atkacpi";case Protocol::Via:return "via_qmk";case Protocol::LenovoWhite:return "lenovo_white";case Protocol::LenovoSpectrum:return "lenovo_spectrum";default:return "unsupported";}
 }
 bool isLenovo(){
  wchar_t maker[128]={};DWORD size=sizeof(maker);
  return RegGetValueW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\BIOS",L"SystemManufacturer",RRF_RT_REG_SZ,nullptr,maker,&size)==ERROR_SUCCESS&&
   (contains(maker,L"LENOVO")||contains(maker,L"Lenovo"));
 }
 bool energy(DWORD input,DWORD& output){
  DWORD count=0;return DeviceIoControl(device,0x83102144,&input,sizeof(input),&output,sizeof(output),&count,nullptr)&&count==sizeof(output);
 }
 int readWhite(){DWORD value=0;return energy(lenovoGuard|2,value)&&(value&1)&&((value&15)>>1)<=3?int((value&15)>>1):-1;}
 bool openWhite(){
  if(!isLenovo())return false;
  device=CreateFileW(L"\\\\.\\EnergyDrv",FILE_READ_DATA|FILE_WRITE_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
  if(device==INVALID_HANDLE_VALUE){device=nullptr;return false;}
  DWORD capability=0;
  if(energy(1,capability)&&(capability&1)&&(capability>>1)>=1&&(capability>>1)<=3){
   lenovoGuard=(capability&~1u)<<3;int level=readWhite();
   if(level>=0&&unsigned(level)<=(capability>>1)){protocol=Protocol::LenovoWhite;ownership.start(level);return true;}
  }
  CloseHandle(device);device=nullptr;return false;
 }
 // Spectrum's independent brightness command leaves profile, RGB and effects untouched.
 int readSpectrum(){
  BYTE data[960]={7,0xcd,0xc0,3};
  if(!hidSet(device,data,sizeof(data)))return -1;
  memset(data,0,sizeof(data));data[0]=7;
  if(!hidGet(device,data,sizeof(data))||data[0]!=7||data[1]!=0xcd||data[4]>9)return -1;
  return data[4];
 }
 bool acpi(DWORD method,DWORD value,DWORD& result) {
  DWORD input[]={method,8,0x00050021,value};
  DWORD output[4]={}, count=0;
  if(!DeviceIoControl(device,0x0022240c,input,sizeof(input),output,sizeof(output),&count,nullptr)||count<sizeof(DWORD)){
   error=GetLastError();return false;
  }
  result=output[0];return true;
 }
 int readAcpi() {
  DWORD state=0;
  if(!acpi(0x53545344,0,state)||!(state&0x10000)||(state&0x20000))return -1;
  unsigned level=state&0x7f;
  return level<=3?static_cast<int>(level):-1;
 }
 bool openAsus() {
  wchar_t maker[128]={};DWORD size=sizeof(maker);
  if(RegGetValueW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\BIOS",L"SystemManufacturer",RRF_RT_REG_SZ,nullptr,maker,&size)!=ERROR_SUCCESS)return false;
  if(!contains(maker,L"ASUS")&&!contains(maker,L"Asus"))return false;
  device=CreateFileW(L"\\\\.\\ATKACPI",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
  if(device==INVALID_HANDLE_VALUE){device=nullptr;error=GetLastError();return false;}
  int level=readAcpi();
  if(level<0){CloseHandle(device);device=nullptr;return false;}
  protocol=Protocol::AsusAcpi;ownership.start(level);return true;
 }
 bool finishIo(BOOL immediate,OVERLAPPED& operation,DWORD expected) {
  DWORD count=0;
  if(!immediate){
   if(GetLastError()!=ERROR_IO_PENDING)return false;
   if(WaitForSingleObject(operation.hEvent,150)!=WAIT_OBJECT_0){
    CancelIoEx(device,&operation);GetOverlappedResult(device,&operation,&count,TRUE);error=ERROR_TIMEOUT;return false;
   }
  }
  return GetOverlappedResult(device,&operation,&count,FALSE)&&count==expected;
 }
 bool exchange(const BYTE request[32],BYTE response[32]) {
  BYTE input[33]={}, output[33]={};memcpy(output+1,request,32);
  OVERLAPPED reading={},writing={};reading.hEvent=readEvent;writing.hEvent=writeEvent;
  ResetEvent(readEvent);ResetEvent(writeEvent);
  BOOL readStarted=ReadFile(device,input,sizeof(input),nullptr,&reading);
  if(!readStarted&&GetLastError()!=ERROR_IO_PENDING)return false;
  BOOL writeStarted=WriteFile(device,output,sizeof(output),nullptr,&writing);
  if(!finishIo(writeStarted,writing,sizeof(output))){
   DWORD ignored=0;CancelIoEx(device,&reading);GetOverlappedResult(device,&reading,&ignored,TRUE);return false;
  }
  // The reader was submitted before the write, so a fast USB reply cannot be lost.
  if(!readStarted){
   DWORD received=0;
   if(WaitForSingleObject(readEvent,150)!=WAIT_OBJECT_0){CancelIoEx(device,&reading);GetOverlappedResult(device,&reading,&received,TRUE);error=ERROR_TIMEOUT;return false;}
  }
  DWORD received=0;
  if(!GetOverlappedResult(device,&reading,&received,FALSE)||received!=sizeof(input)||input[0]!=0||input[1]!=request[0])return false;
  memcpy(response,input+1,32);return true;
 }
 int readVia() {
  BYTE request[32]={0x08,channel,1}, response[32]={};
  if(!exchange(request,response)||response[1]!=channel||response[2]!=1)return -1;
  return response[3];
 }
 bool openVia(unsigned selection=0);
 bool open(unsigned selection=0) {
  if(attempted)return protocol!=Protocol::None;
  attempted=true;
  bool found=(selection==0||selection==1)&&openAsus();
  if(!found&&(selection==0||selection==3))found=openWhite();
  if(!found&&(selection==0||selection==2||selection==3))found=openVia(selection);
  if(found)error=0;
  else if(!error)error=ERROR_NOT_SUPPORTED;
  return found;
 }
 int readCurrent(){return protocol==Protocol::AsusAcpi?readAcpi():protocol==Protocol::Via?readVia():protocol==Protocol::LenovoWhite?readWhite():protocol==Protocol::LenovoSpectrum?readSpectrum():-1;}
 bool write(int level) {
  if(level<0||level>ownership.ceiling)return false;
  if(protocol==Protocol::AsusAcpi){DWORD result=0;if(!acpi(0x53564544,0x80|static_cast<DWORD>(level),result)||result!=1)return false;}
  else if(protocol==Protocol::Via){
   BYTE request[32]={0x07,channel,1,static_cast<BYTE>(level)}, response[32]={};
   if(!exchange(request,response)||response[1]!=channel||response[2]!=1)return false;
  }else if(protocol==Protocol::LenovoWhite){DWORD result=0;if(!energy(lenovoGuard|(DWORD(level)<<16)|3,result))return false;}
  else if(protocol==Protocol::LenovoSpectrum){BYTE data[960]={7,0xce,0xc0,3,static_cast<BYTE>(level)};if(!hidSet(device,data,sizeof(data)))return false;}
  else return false;
  // Remember device quantization, so our own rounded writes are not user changes.
  int actual=readCurrent();if(actual<0)return false;
  ownership.applied(actual);++writeCount;return true;
 }
 unsigned tick(Mode animation,unsigned step) {
  unsigned delay=animation==Busy?100:animation==Waiting?(step%4==3?850:170):frame(animation,step).ms;
  int current=readCurrent();if(current<0)return 0;
  ownership.observe(current);
  unsigned percent=animation==Busy?brightness::envelope(step):frame(animation,step).on?0:100;
  int target=static_cast<int>(brightness::scaled(ownership.ceiling,percent));
  if(target!=current)write(target);
  return delay;
 }
 void close() {
  if(device&&protocol!=Protocol::None){
   int current=readCurrent();
   // A newer user change wins over restoration of an earlier snapshot.
   if(ownership.restore(current)&&current!=ownership.ceiling)write(ownership.ceiling);
  }
  if(device)CloseHandle(device);if(readEvent)CloseHandle(readEvent);if(writeEvent)CloseHandle(writeEvent);
  device=readEvent=writeEvent=nullptr;protocol=Protocol::None;attempted=false;
  if(hidModule)FreeLibrary(hidModule);hidModule=nullptr;hidSet=nullptr;hidGet=nullptr;
 }
};
