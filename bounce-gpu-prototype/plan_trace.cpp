#include "predictive_bounce.hpp"
#include <iostream>
#include <memory>
using namespace mpcnx;
int main(){std::vector<IndexedPicture> p;Tick pts,dur;while(std::cin>>pts>>dur)p.push_back({pts,dur});using S=std::shared_ptr<int>;PredictiveBounce<S> b(p,11,45,16*1024*1024,7,0);
while(b.state()!=NextState::Complete){if(auto j=b.prepare()){std::cout<<"W "<<j->request.lo<<' '<<j->request.hi<<' '<<(j->direction==Direction::Forward?'F':'R')<<'\n';Window<S>w{WindowStatus::Complete,{}};for(auto x:j->expected)w.frames.push_back({x.pts,x.duration,7,1,std::make_shared<int>(1)});if(!b.accept(j->serial,std::move(w)))return 2;}
auto f=b.issue();if(!f)return 3;std::cout<<"P "<<f->frame.pts<<' '<<f->start<<' '<<f->stop<<'\n';if(!b.acknowledge(f->frame.pts))return 4;}}
