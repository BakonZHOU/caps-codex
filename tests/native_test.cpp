#include "../native/core.h"
#include "../native/json.h"
#include "../native/brightness_policy.h"
#include "../native/via_devices.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
 using namespace caps;
 tinyjson::Doc d;const char*s=R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})";
 assert(d.parse(s,(int)strlen(s)));
 assert(d.tokens[d.field(0,"id")].type==tinyjson::Number);
 assert(d.is(d.field(0,"method"),"initialize"));
 auto parse=[&](const char*text){return d.parse(text,(int)strlen(text));};
 assert(parse(R"({"params":{"id":"nested"},"id":3})"));assert(d.is(d.field(d.field(0,"params"),"id"),"nested"));assert(d.tokens[d.field(0,"id")].type==tinyjson::Number);assert(d.field(0,"missing")==-1);
 assert(parse(R"({"x":"\u0061\u4e2d\ud83d\ude00\n"})"));char text[64];assert(d.decode(d.field(0,"x"),text,sizeof(text)));assert(equal(text,"a\xe4\xb8\xad\xf0\x9f\x98\x80\n"));
 assert(parse(R"({"x":"\u0000"})"));assert(!d.decode(d.field(0,"x"),text,sizeof(text)));
 assert(parse(R"({"x":"\ud800"})"));assert(!d.decode(d.field(0,"x"),text,sizeof(text)));
 assert(parse(R"([true,false,null,0,-1,1.2e+3,{},[]])"));
 const char*bad[]={"", "{bad", "{\"x\":}", "[1,]", "{\"a\":1,}", "01", "--1", "1.", "1e+", "true false", "\"\\x\"", "\"\x01\"", "\"\xff\""};for(auto value:bad)assert(!parse(value));
 assert(parse(R"("long")"));char shortBuffer[2];assert(!d.decode(0,shortBuffer,sizeof(shortBuffer)));
 Engine e={};assert(e.mode()==Idle);
 e.apply(Begin,"older","1",1);e.apply(Begin,"newer","2",2);e.apply(Wait,"newer","2",2);assert(e.mode()==Busy);
 e.apply(Wait,"older","1",1);assert(e.mode()==Waiting);
 e.apply(Complete,"newer","2",2);assert(e.mode()==Done);e.finishCompletion();assert(e.mode()==Waiting);
 e.apply(Resume,"older","1",1);assert(e.mode()==Busy);
 e.apply(Begin,"older","3",1);e.apply(Complete,"older","1",1);assert(e.mode()==Busy);
 e.apply(Complete,"older","3",1);assert(e.mode()==Done);e.finishCompletion();assert(e.mode()==Idle);
 e.apply(Resume,"older","3",1);assert(e.mode()==Idle);
 Engine queued={};queued.apply(Begin,"a","1",1);queued.apply(Begin,"b","1",2);queued.apply(Complete,"a","1",1);queued.apply(Complete,"b","1",2);assert(queued.pendingCompletions==2);queued.finishCompletion();assert(queued.mode()==Done);queued.finishCompletion();assert(queued.mode()==Idle);
 Engine disconnect={};disconnect.apply(Begin,"a","1",1);disconnect.apply(Begin,"b","1",2);disconnect.detach(1);assert(disconnect.mode()==Busy);disconnect.detach(2);assert(disconnect.mode()==Idle);
 unsigned flashes=0;for(unsigned phase=0;phase<CompletionFrames;++phase)flashes+=frame(Done,phase).on;assert(flashes==10&&!frame(Done,20).on);
 Engine questions={};questions.apply(Begin,"q","1",1,100);
 questions.apply(Ask,"q","1",1,100);questions.apply(Resume,"q","1",1,200);
 questions.apply(Complete,"q","1",1,300);assert(questions.mode()==Waiting);
 questions.expireQuestions(120099);assert(questions.mode()==Waiting);
 questions.expireQuestions(120100);assert(questions.mode()==Done);
 questions.finishCompletion();assert(questions.mode()==Idle);
 questions.apply(Begin,"q","2",1,200000);questions.apply(Ask,"q","2",1,200100);
 questions.apply(Begin,"q","3",1,200150);assert(questions.mode()==Busy);
 brightness::Ownership brightnessState={};
 brightnessState.start(180);brightnessState.applied(90);brightnessState.observe(90);
 assert(brightnessState.ceiling==180&&brightnessState.restore(90));
 brightnessState.observe(40);assert(brightnessState.ceiling==40&&!brightnessState.restore(40));
 brightnessState.applied(0);assert(brightnessState.restore(0));
 brightnessState.observe(0);assert(brightnessState.ceiling==40);
 brightnessState.observe(12);assert(brightnessState.ceiling==12&&!brightnessState.restore(12));
 assert(brightness::scaled(0,100)==0&&brightness::scaled(1,100)==1);
 assert(brightness::scaled(3,98)==2&&brightness::scaled(255,100)==255);
 assert(brightness::envelope(0)==100&&brightness::envelope(12)==0);
 for(unsigned i=0;i<48;++i)assert(brightness::scaled(12,brightness::envelope(i))<=12);
 for(const auto& device:ViaDevices)assert(device.vid&&device.channel==3);
 puts("PASS: JSON grammar/UTF-8/Unicode/bounds; oldest active turn; completion overlays/queue; stale events; disconnect cleanup; blink patterns");
}
