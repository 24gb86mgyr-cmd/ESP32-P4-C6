#include "nh_port/NexusFrame.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace NH1;
int main() {
    char req[REQUEST+1];
    assert(request(req,1,Op::Ping)==18);
    assert(std::string(req)=="NH1 00000001 PING\n");
    assert(request(req,0xabcdef,Op::C5Status)>0);
    assert(std::string(req)=="NH1 00ABCDEF C5_STATUS\n");
    const std::string good="NH1 00000001 OK 13\n{\"pong\":true}";
    Frame f;
    for(size_t chunk=1;chunk<=20;++chunk){
        f.reset(1,100);
        for(size_t i=0;i<good.size();i+=chunk)
            f.push(reinterpret_cast<const uint8_t*>(good.data()+i),std::min(chunk,good.size()-i),101);
        assert(f.state==Result::Complete&&std::string(f.body)=="{\"pong\":true}");
    }
    auto check=[&](std::string input,Result expected){
        f.reset(1,0);assert(f.push(reinterpret_cast<const uint8_t*>(input.data()),input.size(),10)==expected);};
    check("NH1 00000001 ERR 18\n{\"code\":\"TIMEOUT\"}",Result::Error);
    check("NH1 00000002 OK 13\n{\"pong\":true}",Result::Invalid);
    check("NH1 00000001 OK 1025\n",Result::Invalid);
    check("NH1 00000001 OK -1\n",Result::Invalid);
    check("NH1 00000001 OK 0\n",Result::Invalid);
    check("NH1 00000001 OK 2\n{}X",Result::Invalid);
    check(std::string(65,'A'),Result::Invalid);
    check("NH1 00000001 OK 13\n{\"pong",Result::Waiting);
    assert(f.tick(2010)==Result::Timeout);
    f.reset(1,UINT32_MAX-5000);assert(f.tick(4999)==Result::Timeout);
    f.reset(1,100);assert(f.tick(10100)==Result::Timeout);
    check(good,Result::Complete);
    const uint8_t extra='X';assert(f.push(&extra,1,11)==Result::Invalid);
    const std::string object="{\"name\":\"caf\xC3\xA9\",\"v\":[1,2]}";
    assert(boundedJson(object.c_str(),object.size()));
    const std::string nested=std::string(17,'[')+std::string(17,']');
    assert(!boundedJson(nested.c_str(),nested.size()));
    const char badUtf[]={ '{','"',char(0xC0),char(0x80),'"','}' };
    assert(!boundedJson(badUtf,sizeof badUtf));
    const std::string escaped="{\"name\":\"a\\\"b\"}";
    assert(boundedJson(escaped.c_str(),escaped.size()));
    std::cout<<"NH1 framing: fragmentation, IDs, bounds, errors, deadlines PASS\n";
}
