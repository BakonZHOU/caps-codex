// IDs and brightness channels verified against the-via/keyboards v3 definitions.
#pragma once
struct ViaDevice {unsigned short vid,pid;unsigned char channel;};
inline constexpr ViaDevice ViaDevices[]={
 {0x3434,0x0510,3}, // Keychron C1 Pro ANSI RGB
 {0x3434,0x0526,3}, // Keychron C2 Pro V2 ANSI RGB
 {0x3434,0x0130,3}, // Keychron Q0
 {0x3434,0x0100,3}, // Keychron Q1V1 ANSI
 {0x3434,0x0106,3}, // Keychron Q1V2 ANSI
 {0x3434,0x01a1,3}, // Keychron Q10 ANSI Knob
 {0x3434,0x01e0,3}, // Keychron Q11 ANSI Knob
 {0x320f,0x5045,3}, // GMMK V2 65 ANSI
 {0x320f,0x504a,3}, // GMMK V2 65 ISO
 {0x320f,0x504b,3}, // GMMK V2 96 ANSI
 {0x320f,0x505a,3}, // GMMK V2 96 ISO
 {0x320f,0x5088,3}, // GMMK Numpad
 {0x320f,0x5044,3}, // GMMK Pro
 {0x04d8,0xeed3,3}, // Drop ALT
 {0x359b,0x0006,3}, // Drop ALT V2
 {0x359b,0x0010,3}, // Drop CSTM65
 {0x359b,0x0004,3}, // Drop CSTM80
 {0x04d8,0xeed2,3}, // Drop CTRL
 {0x359b,0x0009,3}, // Drop CTRL V2
 {0x359b,0x0001,3}, // SENSE75
 {0x359b,0x000c,3}, // Drop SHIFT V2
 {0xfffe,0x0005,3}, // MonsGeek M1
 {0xfffe,0x000a,3}, // MonsGeek M5
 {0xfffe,0x0011,3}, // MonsGeek M6
};
