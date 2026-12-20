#include "hp/hinge.hpp"
#include <cassert>
#include <iostream>
using namespace hp;
bool near(float a,float b){return std::abs(a-b)<1e-5;}
void check(Vec a,Vec b){assert(near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z));}
int main(){
 assert(kind("minecraft:oak_door")==Kind::Door);
 assert(kind("minecraft:iron_trapdoor")==Kind::Trapdoor);
 assert(kind("minecraft:bamboo_fence_gate")==Kind::Gate);
 assert(kind("other:oak_door")==Kind::None);
 assert(kind("minecraft:oak_fence")==Kind::None);
 assert(ease(0)==0&&ease(1)==1&&near(ease(.5f),.5f));
 float prev=0;for(int i=0;i<=320;i++){float next=ease(i/320.f);assert(next>=prev);prev=next;}
 float mid=blend(0,1,.4f);assert(near(blend(mid,0,0),mid));
 assert(near(blend(mid,0,1),0));
 constexpr float t=3.f/16;
 for(int axis:{0,2})for(bool side:{false,true})for(bool hingeSide:{false,true}){
  Box closed{{0,0,0},{1,1,1}},opened=closed;int dest=axis==0?2:0;
  closed.lo.at(axis)=side?1-t:0;closed.hi.at(axis)=side?1:t;
  opened.lo.at(dest)=hingeSide?1-t:0;opened.hi.at(dest)=hingeSide?1:t;
  auto h=fromBounds(opened,closed);assert(h);
  check(rotate(center(opened),*h,1),center(closed));check(rotate(center(opened),*h,0),center(opened));
  auto reverse=fromBounds(closed,opened);assert(reverse);
  check(rotate(center(closed),*reverse,1),center(opened));
  auto a=rotate(center(opened),*h,.4f);auto b=rotate(center(closed),*reverse,.6f);check(a,b);
 }
 for(int ax:{0,2})for(bool high:{false,true})for(bool upper:{false,true}){
  Box closed{{0,0,0},{1,1,1}},opened=closed;
  closed.lo.y=upper?1-t:0;closed.hi.y=upper?1:t;
  opened.lo.at(ax)=high?1-t:0;opened.hi.at(ax)=high?1:t;
  auto h=fromBounds(opened,closed);assert(h);check(rotate(center(opened),*h,1),center(closed));
  auto n=rotate(Vec{0,1,0},*h,.7f,true);assert(near(n.x*n.x+n.y*n.y+n.z*n.z,1));
 }
 // Render a pair of native-style upright posts, two rails per wing,
 // plus hinge root caps. Exercise both axes, swing directions, and wall height.
 for(int ax:{0,2})for(int dir:{-1,1})for(float drop:{0.f,.1875f}){
  const int depth=ax==0?2:0;
  std::vector<GateQuad> quads;
  auto face=[&](float w0,float w1,float y0,float y1,float d0,float d1){
   auto v=[&](float w,float y,float d){Vec p{};p.at(ax)=w;p.y=y-drop;p.at(depth)=d;return p;};
   GateQuad q{};
   if(near(d0,d1))q.vertices={v(w0,y0,d0),v(w1,y0,d0),v(w1,y1,d0),v(w0,y1,d0)};
   else if(near(w0,w1))q.vertices={v(w0,y0,d0),v(w0,y0,d1),v(w0,y1,d1),v(w0,y1,d0)};
   else q.vertices={v(w0,y0,d0),v(w1,y0,d0),v(w1,y0,d1),v(w0,y0,d1)};
   quads.push_back(q);
  };
  float root=.5f+dir*.0625f,tip=.5f+dir*.4375f;
  for(int side=0;side<2;++side){
   float l=side?.875f:0.f,r=l+.125f;
   face(l,l,.3125f,1,.4375f,.5625f);face(r,r,.3125f,1,.4375f,.5625f);
   face(l,r,.3125f,1,.4375f,.4375f);face(l,r,.3125f,1,.5625f,.5625f);
   face(l,r,1,1,.4375f,.5625f);
   for(float y:{.375f,.75f}){
    face(l,l,y,y+.125f,root,tip);face(r,r,y,y+.125f,root,tip);
    face(l,r,y,y,root,tip);face(l,r,y+.125f,y+.125f,root,tip);
    face(l,r,y,y+.125f,root,root);face(l,r,y,y+.125f,tip,tip);
   }
  }
  auto plan=gateMesh(quads,ax,dir);
  for(int side=0;side<2;++side){
   auto h=plan.hinge[side];int off=side*17;
   float center=side?.9375f:.0625f;
   assert(near(h.pivot.at(ax),center)&&near(h.pivot.at(depth),.5f));
   for(int q=0;q<5;q++)assert(plan.leaf[off+q]==-1);
   for(int q=5;q<17;q++)assert(plan.leaf[off+q]==side);
   Vec rootCenter{.5f,.5f,.5f},tipCenter=rootCenter;
   rootCenter.at(ax)=tipCenter.at(ax)=center;rootCenter.at(depth)=root;tipCenter.at(depth)=tip;
   for(int n=0;n<=100;n++){
    auto p=rotate(rootCenter,h,n/100.f);
    // The rail root stays inside the fixed post footprint for the whole swing.
    assert(std::abs(p.at(ax)-center)<=.0625f+1e-5f);
    assert(std::abs(p.at(depth)-.5f)<=.0625f+1e-5f);
    Vec f=rotate(tipCenter,h,n/100.f);
    assert(near(std::hypot(f.at(ax)-p.at(ax),f.at(depth)-p.at(depth)),.375f));
    auto v=rotate(Vec{1,0,0},h,n/100.f,true);assert(near(v.x*v.x+v.y*v.y+v.z*v.z,1));
   }
   auto closed=rotate(tipCenter,h,1);assert(near(closed.at(ax),.5f)&&near(closed.at(depth),.5f));
   check(rotate(tipCenter,h,0),tipCenter);
  }
 }
 // Preserve unrelated face bits and expose both sides of a moving hinge.
 Pos moving{15,15,-16};
 assert(exposure(moving,moving)==allFaces);
 for(unsigned f=0;f<6;f++){auto p=neighbor(moving,f);assert(exposure(p,moving)==(1u<<(f^1u)));}
 assert(exposure({12,10,4},moving)==0);
 auto m=exposed(0x100,0x23f,0x15);assert(m.requested==0x115&&m.occluded==0x22a);
 assert((sectionOrigin(moving)==Pos{0,0,-16}));
 assert((sectionOrigin(neighbor(moving,1))==Pos{0,16,-16}));
 assert((sectionOrigin(neighbor(moving,5))==Pos{16,0,-16}));
 assert((sectionOrigin(neighbor(moving,2))==Pos{0,0,-32}));
 assert(inSection(moving,sectionOrigin(moving)));
 std::cout<<"Hinge tests passed: families, eased reversal, all plate orientations, rigid gate wings, measured hinge contact and closed center seam, unit normals, face masks and cross-section halo.\n";
}
