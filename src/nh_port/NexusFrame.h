#pragma once
// SPDX-License-Identifier: MIT
// NH1 application framing, independent of Arduino, BLE and JSON libraries.
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace NH1 {
constexpr char SERVICE[]="6f1c5a10-45c7-4e84-93d0-ca4d2afac601";
constexpr char RX[]="6f1c5a10-45c7-4e84-93d0-ca4d2afac602";
constexpr char TX[]="6f1c5a10-45c7-4e84-93d0-ca4d2afac603";
constexpr size_t CHUNK=20, REQUEST=128, HEADER=64, PAYLOAD=1024;
constexpr uint32_t PARTIAL_MS=2000, DEADLINE_MS=10000;
enum class Op : uint8_t { Ping, Status, NexusStatus, C5Status };
inline const char *opName(Op op) {
    switch(op){case Op::Ping:return "PING";case Op::Status:return "STATUS";
    case Op::NexusStatus:return "NEXUS_STATUS";case Op::C5Status:return "C5_STATUS";}
    return nullptr;
}
inline size_t request(char (&buf)[REQUEST+1],uint32_t id,Op op) {
    const char *name=opName(op); if(!name)return 0;
    int n=snprintf(buf,sizeof buf,"NH1 %08lX %s\n",static_cast<unsigned long>(id),name);
    return n>0&&size_t(n)<=REQUEST?size_t(n):0;
}
// Before an embedded JSON library recurses or allocates, bound nesting and
// reject invalid UTF-8 / raw control bytes. The JSON library checks grammar.
inline bool boundedJson(const char *b,size_t n) {
    if(!b||n<2||n>PAYLOAD)return false;
    bool quoted=false,escape=false;unsigned depth=0;
    for(size_t i=0;i<n;++i){
        unsigned char c=b[i];
        if(c>=0x80){
            unsigned need=0;uint32_t cp=0,min=0;
            if(c>=0xC2&&c<=0xDF){need=1;cp=c&31;min=0x80;}
            else if(c>=0xE0&&c<=0xEF){need=2;cp=c&15;min=0x800;}
            else if(c>=0xF0&&c<=0xF4){need=3;cp=c&7;min=0x10000;}
            else return false;
            if(!quoted||escape||i+need>=n)return false;
            while(need--){unsigned char x=b[++i];if((x&0xC0)!=0x80)return false;cp=(cp<<6)|(x&63);}
            if(cp<min||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF))return false;
            continue;
        }
        if(quoted){
            if(c<32)return false;
            if(escape){escape=false;continue;}
            if(c=='\\'){escape=true;continue;}
            if(c=='"')quoted=false;
        }else{
            if(c=='"')quoted=true;
            else if(c=='{'||c=='['){if(++depth>16)return false;}
            else if(c=='}'||c==']'){if(!depth)return false;--depth;}
            else if(c<32&&c!='\n'&&c!='\r'&&c!='\t')return false;
        }
    }
    return !quoted&&!escape&&!depth;
}
enum class Result { Waiting, Complete, Error, Invalid, Timeout };
struct Frame {
    char header[HEADER+1]{}, body[PAYLOAD+1]{}, expected[9]{};
    size_t headUsed=0, used=0, length=0;
    bool headerDone=false, remoteError=false, partial=false;
    uint32_t began=0,last=0;
    Result state=Result::Waiting;
    void reset(uint32_t id,uint32_t now) {
        snprintf(expected,sizeof expected,"%08lX",static_cast<unsigned long>(id));
        headUsed=used=length=0; headerDone=remoteError=partial=false;
        header[0]=body[0]=0;began=last=now;state=Result::Waiting;
    }
    Result tick(uint32_t now) {
        if(state==Result::Waiting &&
          (uint32_t(now-began)>=DEADLINE_MS || (partial&&uint32_t(now-last)>=PARTIAL_MS)))
            state=Result::Timeout;
        return state;
    }
    bool parseHeader() {
        // NH1 + ID + separator + OK/ERR + separator + decimal length.
        if(headUsed<17||strncmp(header,"NH1 ",4)||memcmp(header+4,expected,8)||header[12]!=' ')return false;
        const char *p=header+13;
        if(!strncmp(p,"OK ",3)){p+=3;remoteError=false;}
        else if(!strncmp(p,"ERR ",4)){p+=4;remoteError=true;}
        else return false;
        if(!*p)return false;
        size_t len=0;
        for(;*p;++p){
            if(*p<'0'||*p>'9')return false;
            len=len*10+size_t(*p-'0');if(len>PAYLOAD)return false;
        }
        // JSON object cannot occupy fewer than two bytes.
        if(len<2)return false;
        length=len;return true;
    }
    Result push(const uint8_t *bytes,size_t n,uint32_t now) {
        if(tick(now)!=Result::Waiting){
            if(n&&(state==Result::Complete||state==Result::Error))state=Result::Invalid;
            return state;
        }
        if(!bytes&&n){state=Result::Invalid;return state;}
        for(size_t i=0;i<n;++i) {
            if(state!=Result::Waiting){state=Result::Invalid;break;}
            unsigned char c=bytes[i];last=now;partial=true;
            if(!headerDone) {
                if(c=='\n'){
                    header[headUsed]=0;
                    if(!parseHeader()){state=Result::Invalid;break;}
                    headerDone=true;
                } else if(c<32||c>126||headUsed>=HEADER-1){state=Result::Invalid;break;}
                else header[headUsed++]=char(c);
            } else {
                if(c==0||used>=length){state=Result::Invalid;break;}
                body[used++]=char(c);
                if(used==length){
                    body[used]=0;state=remoteError?Result::Error:Result::Complete;
                }
            }
        }
        return state;
    }
};
}
