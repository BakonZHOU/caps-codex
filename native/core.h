#pragma once
// Allocation-free state machine. Shared by all local MCP connections.
namespace caps {
enum Mode : unsigned { Idle, Busy, Waiting, Done };
enum Event : unsigned { Begin, Resume, Wait, Ask, Complete, Cancel };
inline bool equal(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
inline bool copy(char*dst,unsigned capacity,const char*src){unsigned n=0;while(src[n]){if(n+1>=capacity)return false;++n;}for(unsigned i=0;i<=n;++i)dst[i]=src[i];return true;}
struct Task {char session[160];char turn[160];unsigned owner;Mode mode;unsigned long long started; unsigned long long questionUntil; bool deferredCompletion;};
struct Engine {
 Task tasks[128];unsigned pendingCompletions;unsigned pendingQuestions;unsigned long long sequence;
 Mode base()const{const Task*oldest=nullptr;for(const auto&t:tasks)if(t.mode!=Idle&&(!oldest||t.started<oldest->started))oldest=&t;return oldest?oldest->mode:Idle;}
 Mode mode()const{
  if(pendingCompletions)return Done;
  if(pendingQuestions)return Waiting;
  for(const auto&t:tasks)if(t.questionUntil)return Waiting;
  return base();
 }
 void expireQuestions(unsigned long long now){
  for(auto&t:tasks)if(t.questionUntil&&now>=t.questionUntil){
   t.questionUntil=0;
   if(t.deferredCompletion&&pendingCompletions<128)++pendingCompletions;
   t.deferredCompletion=false;
  }
 }
 void finishCompletion(){if(pendingCompletions)--pendingCompletions;}
 bool apply(Event event,const char*session,const char*turn,unsigned owner,unsigned long long now=0){
  Task*t=nullptr;Task*free=nullptr;
  for(auto&entry:tasks){if(equal(entry.session,session)&&entry.session[0]){t=&entry;break;}if(!free&&entry.mode==Idle&&!entry.questionUntil)free=&entry;}
  if(t&&turn[0]&&t->turn[0]&&!equal(t->turn,turn)&&event!=Begin)return false;
  if(!t){if(event==Cancel||!free)return false;t=free;*t={};copy(t->session,160,session);copy(t->turn,160,turn);t->mode=Busy;t->started=++sequence;}
  // A terminal hook may arrive on a new MCP connection after the old one closed.
  bool disconnected=t->mode==Idle&&t->owner==0;
  t->owner=owner;Mode old=t->mode;
  switch(event){
   case Begin:
    if(!equal(t->turn,turn)||t->mode==Idle)t->started=++sequence;
    copy(t->turn,160,turn);t->mode=Busy;t->questionUntil=0;t->deferredCompletion=false;break;
   case Resume:if(t->mode!=Idle)t->mode=Busy;break;
   case Wait:if(t->mode!=Idle)t->mode=Waiting;break;
   case Ask: t->questionUntil=now+120000;break;
   case Complete:
    if(t->mode!=Idle||disconnected){
     t->mode=Idle;
     if(t->questionUntil)t->deferredCompletion=true;
     else if(pendingCompletions<128)++pendingCompletions;
    }
    break;
   case Cancel:t->mode=Idle;t->questionUntil=0;t->deferredCompletion=false;break;
  }
  return old!=t->mode||event==Begin;
 }
 void detach(unsigned owner){for(auto&t:tasks)if(t.owner==owner&&t.mode!=Idle){t.mode=Idle;t.owner=0;}}
};
inline constexpr unsigned CompletionFrames=21;
struct Frame {bool on;unsigned ms;};
inline Frame frame(Mode mode,unsigned phase){switch(mode){case Busy:return {phase%2==0,phase%2==0?800u:1200u};case Waiting:{const Frame pattern[]={{true,100},{false,100},{true,100},{false,1000}};return pattern[phase%4];}case Done:return {phase<CompletionFrames&&phase%2==1,phase==0?1u:300u};default:return {false,0};}}
inline const char*name(Mode m){return m==Busy?"busy":m==Waiting?"waiting":m==Done?"done":"idle";}
}
