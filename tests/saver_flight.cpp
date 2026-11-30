#include "../FlightDeck/saver_flight.h"
#include <cassert>
#include <cmath>
#include <initializer_list>

int main(){
  using namespace saverFlight;
  for(const Course &course:courses){
    bool visited[12][16]={};
    bool left=false,right=false,top=false,bottom=false;
    Position last=position(course,0,320,240);
    for(unsigned t=frameMs;t<=15*60000;t+=frameMs){
      Position p=position(course,t,320,240);
      assert(p.x>=radius && p.x<320-radius && p.y>=radius && p.y<240-radius);
      visited[p.y/20][p.x/20]=true;
      left|=p.x==radius;right|=p.x==319-radius;
      top|=p.y==radius;bottom|=p.y==239-radius;
      assert(std::abs(p.x-last.x)<=2 && std::abs(p.y-last.y)<=2);
      last=p;
    }
    assert(left && right && top && bottom);
    for(auto &row:visited)for(bool seen:row)assert(seen);
    for(bool horizontal:{false,true}){
      unsigned crossing=horizontal?course.crossX:course.crossY;
      unsigned phase=horizontal?course.phaseX:course.phaseY;
      for(unsigned wall=3;wall<=4;wall++){
        uint64_t hit=wall*crossing-phase;
        auto before=position(course,hit-200,320,240);
        auto at=position(course,hit,320,240);
        auto after=position(course,hit+200,320,240);
        assert((horizontal?before.x:before.y)==(horizontal?after.x:after.y));
        assert((horizontal?at.x:at.y)==(wall%2?(horizontal?319:239)-radius:radius));
        float sum=horizontal?before.heading+after.heading:std::fabs(before.heading+after.heading)-180.f;
        assert(std::fabs(sum)<.01f);
      }
    }
  }
}
