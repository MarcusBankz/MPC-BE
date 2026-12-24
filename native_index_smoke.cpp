#include "native_packet_index.hpp"
#include <iostream>
int main(int argc,char** argv){try{if(argc!=2)return 2;std::atomic_bool cancel{false};mpcnx::NativePacketIndex index(argv[1],cancel);auto frames=index.pictures(0,std::numeric_limits<mpcnx::Tick>::max());for(auto f:frames){auto groups=index.read({f.pts,f.pts+1,1,120,16*1024*1024},cancel);bool found=false;for(auto& g:groups)found|=g.expected.count(f.pts)!=0;if(!found)return 3;}std::cout<<frames.size()<<" indexed frames verified\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
