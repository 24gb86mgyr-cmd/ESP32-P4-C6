#include "nh_port/NexusFrame.h"
#include <iostream>
#include <iterator>
#include <string>
int main(int argc,char **argv){
  if(argc==2&&std::string(argv[1])=="requests"){
    char req[NH1::REQUEST+1];for(auto op:{NH1::Op::Ping,NH1::Op::Status,NH1::Op::NexusStatus,NH1::Op::C5Status}){
     auto n=NH1::request(req,0x1234ABCD,op);std::cout.write(req,n);
    }return 0;
  }
  std::string bytes((std::istreambuf_iterator<char>(std::cin)),{});NH1::Frame frame;frame.reset(0x1234ABCD,0);
  for(size_t i=0;i<bytes.size();i+=NH1::CHUNK) frame.push(reinterpret_cast<const uint8_t*>(bytes.data()+i),std::min(NH1::CHUNK,bytes.size()-i),1);
  if(!NH1::boundedJson(frame.body,frame.used))return 1;
  if(frame.state==NH1::Result::Complete)std::cout<<"OK ";else if(frame.state==NH1::Result::Error)std::cout<<"ERR ";else return 2;
  std::cout<<frame.body;
}
