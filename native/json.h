#pragma once
// Bounded recursive-descent JSON parser. No allocation, no CRT, no dependency.
// Every value is validated; tokens allow traversal without copying payloads.
namespace tinyjson {
enum Type { Object,Array,String,Number,Boolean,Null };
struct Token {int start,end,next;Type type;};
struct Doc {
 const char*s;int length,pos,count;Token tokens[256];
 static bool space(char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
 static bool digit(char c){return c>='0'&&c<='9';}
 static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
 void ws(){while(pos<length&&space(s[pos]))++pos;}
 bool literal(const char*text){for(int i=0;text[i];++i)if(pos>=length||s[pos++]!=text[i])return false;return true;}
 int value(int depth){
  ws();if(pos>=length||depth>24||count>=256)return -1;int index=count++;Token&t=tokens[index];t.start=pos;char c=s[pos++];
  if(c=='{'||c=='['){t.type=c=='{'?Object:Array;ws();char close=c=='{'?'}':']';if(pos<length&&s[pos]==close)++pos;else for(;;){
    if(c=='{'){ws();if(pos>=length||s[pos]!='"'||value(depth+1)<0)return -1;ws();if(pos>=length||s[pos++]!=':')return -1;}
    if(value(depth+1)<0)return -1;ws();if(pos>=length)return -1;char separator=s[pos++];if(separator==close)break;if(separator!=',')return -1;
   }
  }else if(c=='"'){
   t.type=String;bool ended=false;
   while(pos<length){unsigned char a=(unsigned char)s[pos++];if(a=='"'){ended=true;break;}if(a<32)return -1;
    if(a=='\\'){if(pos>=length)return -1;char e=s[pos++];if(e=='u'){for(int k=0;k<4;++k)if(pos>=length||hex(s[pos++])<0)return -1;}else if(e!='"'&&e!='\\'&&e!='/'&&e!='b'&&e!='f'&&e!='n'&&e!='r'&&e!='t')return -1;}
    else if(a>=128){int n=a>=0xc2&&a<=0xdf?1:a>=0xe0&&a<=0xef?2:a>=0xf0&&a<=0xf4?3:-1;if(n<0||pos+n>length)return -1;unsigned char first=(unsigned char)s[pos];if((a==0xe0&&first<0xa0)||(a==0xed&&first>=0xa0)||(a==0xf0&&first<0x90)||(a==0xf4&&first>=0x90))return -1;for(int k=0;k<n;++k)if(((unsigned char)s[pos++]&0xc0)!=0x80)return -1;}
   }if(!ended)return -1;
  }else if(c=='t'){t.type=Boolean;if(!literal("rue"))return -1;}else if(c=='f'){t.type=Boolean;if(!literal("alse"))return -1;}else if(c=='n'){t.type=Null;if(!literal("ull"))return -1;}
  else {t.type=Number;--pos;if(s[pos]=='-')++pos;if(pos>=length)return -1;if(s[pos]=='0')++pos;else{if(s[pos]<'1'||s[pos]>'9')return -1;while(pos<length&&digit(s[pos]))++pos;}if(pos<length&&s[pos]=='.'){++pos;if(pos>=length||!digit(s[pos]))return -1;while(pos<length&&digit(s[pos]))++pos;}if(pos<length&&(s[pos]=='e'||s[pos]=='E')){++pos;if(pos<length&&(s[pos]=='+'||s[pos]=='-'))++pos;if(pos>=length||!digit(s[pos]))return -1;while(pos<length&&digit(s[pos]))++pos;}}
  t.end=pos;t.next=count;return index;
 }
 bool parse(const char*text,int size){s=text;length=size;pos=count=0;if(value(0)!=0)return false;ws();return pos==length;}
 bool decode(int index,char*out,unsigned capacity)const{
  if(index<0||index>=count||tokens[index].type!=String||!capacity)return false;auto&t=tokens[index];unsigned n=0;
  for(int i=t.start+1;i<t.end-1;++i){unsigned c=(unsigned char)s[i];if(c=='\\'){
    char e=s[++i];if(e=='u'){unsigned cp=0;for(int k=0;k<4;++k)cp=cp*16+hex(s[++i]);
     if(cp>=0xd800&&cp<=0xdbff){if(i+6>=t.end||s[i+1]!='\\'||s[i+2]!='u')return false;i+=2;unsigned lo=0;for(int k=0;k<4;++k)lo=lo*16+hex(s[++i]);if(lo<0xdc00||lo>0xdfff)return false;cp=0x10000+((cp-0xd800)<<10)+(lo-0xdc00);}else if(cp>=0xdc00&&cp<=0xdfff)return false;
     if(cp==0)return false;unsigned bytes=cp<0x80?1:cp<0x800?2:cp<0x10000?3:4;if(n+bytes>=capacity)return false;
     if(bytes==1)out[n++]=(char)cp;else{out[n++]=(char)((bytes==2?0xc0:bytes==3?0xe0:0xf0)|(cp>>(6*(bytes-1))));for(unsigned k=bytes-1;k>0;--k)out[n++]=(char)(0x80|((cp>>(6*(k-1)))&63));}continue;
    }c=e=='b'?'\b':e=='f'?'\f':e=='n'?'\n':e=='r'?'\r':e=='t'?'\t':(unsigned char)e;
   }if(!c||n+1>=capacity)return false;out[n++]=(char)c;
  }out[n]=0;return true;
 }
 bool is(int index,const char*text)const{char b[192];return decode(index,b,sizeof(b))&&caps::equal(b,text);}
 int field(int object,const char*key)const{if(object<0||object>=count||tokens[object].type!=Object)return -1;for(int i=object+1;i<tokens[object].next;){int v=i+1;if(is(i,key))return v;i=tokens[v].next;}return -1;}
};
}
