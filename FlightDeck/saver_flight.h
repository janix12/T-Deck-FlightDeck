#pragma once
#include <stdint.h>
#include <math.h>

namespace saverFlight {
constexpr int radius=11; // Bounding radius of the small, rotated radar silhouette.
constexpr unsigned frameMs=80;
struct Course {unsigned crossX,crossY,phaseX,phaseY;}; // Milliseconds between walls and initial offsets.
constexpr Course courses[]={{18200,23270,15500,6400},{25840,13570,39000,11600}};
struct Position {int x,y;float heading;};

// Fold elapsed time at each wall. A delayed frame retains its travel distance.
inline int axis(uint64_t ms,unsigned crossing,unsigned phase,int extent,float &velocity){
  unsigned tick=(ms+phase)%(2*crossing);
  bool forward=tick<crossing;
  unsigned distance=forward?tick:2*crossing-tick;
  velocity=(forward?extent:-extent)/float(crossing);
  return radius+(distance*extent+crossing/2)/crossing;
}
inline Position position(const Course &course,uint64_t ms,int width,int height){
  float vx,vy;
  int x=axis(ms,course.crossX,course.phaseX,width-1-2*radius,vx);
  int y=axis(ms,course.crossY,course.phaseY,height-1-2*radius,vy);
  return {x,y,atan2f(vx,-vy)*57.2957795f}; // Radar headings are clockwise from north.
}
}
