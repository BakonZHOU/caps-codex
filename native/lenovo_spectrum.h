#pragma once

inline bool NativeBrightness::openSpectrum() {
 if(!isLenovo())return false;
 HMODULE hid=LoadLibraryW(L"hid.dll"), setup=LoadLibraryW(L"setupapi.dll");
 if(!hid||!setup){if(hid)FreeLibrary(hid);if(setup)FreeLibrary(setup);return false;}
 auto getDevs=reinterpret_cast<GetDevs>(GetProcAddress(setup,"SetupDiGetClassDevsW"));
 auto enumerate=reinterpret_cast<EnumInterfaces>(GetProcAddress(setup,"SetupDiEnumDeviceInterfaces"));
 auto detail=reinterpret_cast<GetDetail>(GetProcAddress(setup,"SetupDiGetDeviceInterfaceDetailW"));
 auto destroy=reinterpret_cast<DestroyList>(GetProcAddress(setup,"SetupDiDestroyDeviceInfoList"));
 auto guidFn=reinterpret_cast<decltype(&HidD_GetHidGuid)>(GetProcAddress(hid,"HidD_GetHidGuid"));
 auto attributes=reinterpret_cast<decltype(&HidD_GetAttributes)>(GetProcAddress(hid,"HidD_GetAttributes"));
 auto getData=reinterpret_cast<decltype(&HidD_GetPreparsedData)>(GetProcAddress(hid,"HidD_GetPreparsedData"));
 auto freeData=reinterpret_cast<decltype(&HidD_FreePreparsedData)>(GetProcAddress(hid,"HidD_FreePreparsedData"));
 auto getCaps=reinterpret_cast<decltype(&HidP_GetCaps)>(GetProcAddress(hid,"HidP_GetCaps"));
 auto setFeature=reinterpret_cast<decltype(&HidD_SetFeature)>(GetProcAddress(hid,"HidD_SetFeature"));
 auto getFeature=reinterpret_cast<decltype(&HidD_GetFeature)>(GetProcAddress(hid,"HidD_GetFeature"));
 bool found=false;
 if(getDevs&&enumerate&&detail&&destroy&&guidFn&&attributes&&getData&&freeData&&getCaps){
  GUID guid;guidFn(&guid);
  HDEVINFO list=getDevs(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
  if(list!=INVALID_HANDLE_VALUE){
   for(DWORD i=0;!found;++i){
    SP_DEVICE_INTERFACE_DATA entry={sizeof(entry)};
    if(!enumerate(list,nullptr,&guid,i,&entry))break;
    DWORD size=0;detail(list,&entry,nullptr,0,&size,nullptr);
    if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||size>65536)continue;
    auto data=static_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(HeapAlloc(GetProcessHeap(),0,size));
    if(!data)break;
    data->cbSize=sizeof(*data);
    bool spectrum=false;
    if(detail(list,&entry,data,size,nullptr,nullptr)){
     HANDLE probe=CreateFileW(data->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
     if(probe!=INVALID_HANDLE_VALUE){
      HIDD_ATTRIBUTES attr={sizeof(attr)};HIDP_CAPS caps={};PHIDP_PREPARSED_DATA parsed=nullptr;
      if(attributes(probe,&attr)&&getData(probe,&parsed)){
       if(getCaps(parsed,&caps)==HIDP_STATUS_SUCCESS){
        spectrum=attr.VendorID==0x048d&&caps.FeatureReportByteLength==960&&setFeature&&getFeature;
       }
       freeData(parsed);
      }
      CloseHandle(probe);
     }
     if(spectrum){
      device=CreateFileW(data->DevicePath,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
      if(device!=INVALID_HANDLE_VALUE){
       hidSet=setFeature;hidGet=getFeature;
       BYTE report[960]={7,0xd1,0xc0,3};
       bool compatible=hidSet(device,report,sizeof(report))!=FALSE;
       memset(report,0,sizeof(report));report[0]=7;
       compatible=compatible&&hidGet(device,report,sizeof(report))&&report[0]==7&&report[1]==0xd1&&report[4]==0;
       int level=compatible?readSpectrum():-1;
       if(level>=0){protocol=Protocol::LenovoSpectrum;ownership.start(level);hidModule=hid;found=true;}
       else {CloseHandle(device);device=nullptr;hidSet=nullptr;hidGet=nullptr;}
      }else device=nullptr;
     }
    }
    HeapFree(GetProcessHeap(),0,data);
   }
   destroy(list);
  }
 }
 FreeLibrary(setup);if(!found||!hidModule)FreeLibrary(hid);return found;
}
