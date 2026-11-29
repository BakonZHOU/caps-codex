#pragma once
namespace brightness {
// A 2.4 s envelope with no writes above the most recent user-selected ceiling.
inline unsigned envelope(unsigned step) {
 constexpr unsigned values[]={100,98,93,85,75,63,50,37,25,15,7,2,0,2,7,15,25,37,50,63,75,85,93,98};
 return values[step%24];
}
inline unsigned scaled(unsigned ceiling,unsigned percent) {return ceiling*percent/100;}
struct Ownership {
 int ceiling, observed;
 bool wrote;
 void start(int value){ceiling=observed=value;wrote=false;}
 void observe(int value){if(value!=observed){ceiling=value;wrote=false;}observed=value;}
 void applied(int actual){observed=actual;wrote=true;}
 bool restore(int current)const{return wrote&&current==observed;}
};
}
