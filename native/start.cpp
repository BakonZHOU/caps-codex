#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern "C" void __cdecl __security_init_cookie();
extern "C" void WINAPI run();
// This tiny startup unit is compiled without /GS so the cookie can be seeded
// before entering any protected code. All parser/controller code uses /GS.
extern "C" void WINAPI entry(){
 __security_init_cookie();
 run();ExitProcess(0);
}
