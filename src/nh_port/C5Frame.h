#pragma once
// SPDX-License-Identifier: MIT
// Framing parser ported from Night-Heron/firmware/R03.0/src/C5Frame.h
// at c0f007e04794ce8e7069b04572a85225708aabc7 (parser logic unchanged).
#include <cstdio>
#include <cstring>
#include <cstdint>
namespace NH {
struct C5Frame {
 static constexpr unsigned LIMIT=65536, LINE=512, OUT=4096;
 char begin[32]{},end[32]{},line[LINE+1]{},text[OUT+1]{},stray[41]{};unsigned n=0,used=0,total=0;bool begun=false,done=false,error=false,pong=false,truncated=false,needPong=false;
 void reset(const char* id,bool ping){n=used=total=0;begun=done=error=pong=truncated=false;line[0]=text[0]=stray[0]=0;snprintf(begin,sizeof begin,"@C5 BEGIN %s",id);snprintf(end,sizeof end,"@C5 END %s",id);needPong=ping;}
 void push(unsigned char c){if(done||error)return;if(c==0){error=true;return;}if(++total>LIMIT){error=true;return;}if(c!='\n'){if(n==LINE){error=true;return;}line[n++]=char(c);return;}if(n&&line[n-1]=='\r')--n;line[n]=0;
  if(!begun){if(!strcmp(line,begin))begun=true;else if(!stray[0]){unsigned k=0;for(unsigned i=0;i<n&&k<40;++i){unsigned char v=(unsigned char)line[i];stray[k++]=(v>=32&&v<=126)?char(v):'.';}stray[k]=0;}}
  else if(!strcmp(line,end)){done=!needPong||pong;error=!done;}
  else if(!strncmp(line,"@C5 ",4))error=true;
  else {if(!strcmp(line,"PONG")||!strcmp(line,"PONG FROM ESP32-C5"))pong=true;for(unsigned i=0;i<n;++i){unsigned char v=line[i];if(used<OUT)text[used++]=(v>=32&&v<=126)?char(v):'.';else truncated=true;}if(used<OUT)text[used++]='\n';else truncated=true;text[used]=0;}
  n=0;
 }
};
}
