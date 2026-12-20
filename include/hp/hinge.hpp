#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <cstdint>
#include <array>
#include <span>
#include <vector>
namespace hp {
struct Pos{int x,y,z; bool operator==(const Pos&)const=default;};
struct Vec{float x,y,z; float& at(int i){return i==0?x:i==1?y:z;} float at(int i)const{return i==0?x:i==1?y:z;}};
struct Box{Vec lo,hi;};
enum class Kind{None,Door,Trapdoor,Gate};
inline Kind kind(std::string_view n){
 if(!n.starts_with("minecraft:"))return Kind::None;
 if(n.ends_with("trapdoor"))return Kind::Trapdoor;
 if(n.ends_with("fence_gate"))return Kind::Gate;
 if(n.ends_with("_door")||n=="minecraft:door")return Kind::Door;
 return Kind::None;
}
inline float ease(float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);}
inline float blend(float a,float b,float t){return a+(b-a)*ease(t);}
inline bool finite(Vec a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
struct Hinge{Vec pivot{};int a=0,b=2;float radians=0;};
inline Vec rotate(Vec v,const Hinge& h,float amount,bool normal=false){
 float x=v.at(h.a)-(normal?0:h.pivot.at(h.a)),y=v.at(h.b)-(normal?0:h.pivot.at(h.b));
 float c=std::cos(h.radians*amount),s=std::sin(h.radians*amount);
 v.at(h.a)=x*c-y*s+(normal?0:h.pivot.at(h.a));v.at(h.b)=x*s+y*c+(normal?0:h.pivot.at(h.b));return v;
}
inline int thin(Box b){
 int ax=0;for(int i=1;i<3;++i)if(b.hi.at(i)-b.lo.at(i)<b.hi.at(ax)-b.lo.at(ax))ax=i;
 return b.hi.at(ax)-b.lo.at(ax)<.34f?ax:-1;
}
inline Vec center(Box b){return {(b.lo.x+b.hi.x)*.5f,(b.lo.y+b.hi.y)*.5f,(b.lo.z+b.hi.z)*.5f};}
// A rigid quarter-turn from the destination's native plate to the previous one.
// The intersection of the two thin center planes is the actual hinge axis.
inline std::optional<Hinge> fromBounds(Box target,Box other){
 int a=thin(target),b=thin(other);if(a<0||b<0||a==b)return {};
 Vec t=center(target),o=center(other),p=t;p.at(b)=o.at(b);
 float u=t.at(a)-p.at(a),v=t.at(b)-p.at(b);
 float w=o.at(a)-p.at(a),z=o.at(b)-p.at(b);
 float cross=u*z-v*w;if(std::abs(cross)<.02f)return {};
 return Hinge{p,a,b,std::copysign(1.57079632679f,cross)};
}
// Native facing order: down, up, north, south, west, east.
constexpr unsigned allFaces=0x3f;
constexpr Pos neighbor(Pos p,unsigned face){
 switch(face){case 0:--p.y;break;case 1:++p.y;break;case 2:--p.z;break;case 3:++p.z;break;case 4:--p.x;break;case 5:++p.x;break;default:break;}return p;
}
constexpr bool inSection(Pos p,Pos o){return p.x>=o.x&&p.x<o.x+16&&p.y>=o.y&&p.y<o.y+16&&p.z>=o.z&&p.z<o.z+16;}
constexpr Pos sectionOrigin(Pos p){return {p.x&~15,p.y&~15,p.z&~15};}
constexpr unsigned exposure(Pos cell,Pos moving){
 if(cell==moving)return allFaces;
 for(unsigned f=0;f<6;f++)if(neighbor(moving,f)==cell)return 1u<<(f^1u);
 return 0;
}
struct FaceMasks{uint64_t requested,occluded;};
constexpr FaceMasks exposed(uint64_t requested,uint64_t occluded,unsigned force){
 const auto bits=uint64_t(force&allFaces);return {requested|bits,occluded&~bits};
}
// Native open gate mesh: identify the two leaf groups first, then use ONE
// measured hinge for every face on each leaf. The leaf's width centerline
// intersects the fixed post's depth centerline at the vertical hinge axis.
struct GateQuad {
 std::array<Vec,4> vertices;
 Box box() const {
  Box b{vertices[0],vertices[0]};
  for(auto v:vertices)for(int i=0;i<3;i++){
   b.lo.at(i)=std::min(b.lo.at(i),v.at(i));
   b.hi.at(i)=std::max(b.hi.at(i),v.at(i));
  }
  return b;
 }
};
struct GatePlan {
 std::array<Hinge,2> hinge{};
 std::vector<int8_t> leaf; // -1 = fixed post, 0 = left wing, 1 = right wing
};
inline GatePlan gateMesh(std::span<const GateQuad> quads,int widthAxis,int preferredSign){
 constexpr float eps=.002f, halfPi=1.57079632679f;
 const int depth=widthAxis==0?2:0;
 GatePlan out;out.leaf.assign(quads.size(),-1);
 std::vector<Box> boxes;boxes.reserve(quads.size());for(auto& q:quads)boxes.push_back(q.box());
 struct Side{float wmin=2,wmax=-1,dmin=2,dmax=-1;float postMin=2,postMax=-1,postHeight=0;};
 std::array<Side,2> sides{};
 auto sideOf=[&](Box b){return (b.lo.at(widthAxis)+b.hi.at(widthAxis))*.5f<.5f?0:1;};
 auto across=[&](Box b){return b.lo.at(widthAxis)<.49f&&b.hi.at(widthAxis)>.51f;};
 // Tall, centered upright faces describe the actual fixed post depth.
 for(auto b:boxes){
  if(across(b))continue;
  auto& s=sides[sideOf(b)];
  float height=b.hi.y-b.lo.y;
  if(height<.42f||b.lo.at(depth)<.375f-eps||b.hi.at(depth)>.625f+eps)continue;
  if(b.hi.at(widthAxis)-b.lo.at(widthAxis)>.25f)continue;
  if(height>s.postHeight+eps){s.postMin=2;s.postMax=-1;s.postHeight=height;}
  if(height>=s.postHeight-eps){
   s.postMin=std::min(s.postMin,b.lo.at(depth));s.postMax=std::max(s.postMax,b.hi.at(depth));
  }
 }
 for(auto& s:sides)if(s.postMin>=s.postMax-eps){s.postMin=.4375f;s.postMax=.5625f;}
 // All faces extending outside the post footprint belong to their wing.
 for(size_t i=0;i<boxes.size();++i){
  auto b=boxes[i];if(across(b))continue;
  int side=sideOf(b);auto& s=sides[side];
  if(b.lo.at(depth)>=s.postMin-eps&&b.hi.at(depth)<=s.postMax+eps)continue;
  out.leaf[i]=int8_t(side);
  s.wmin=std::min(s.wmin,b.lo.at(widthAxis));s.wmax=std::max(s.wmax,b.hi.at(widthAxis));
  s.dmin=std::min(s.dmin,b.lo.at(depth));s.dmax=std::max(s.dmax,b.hi.at(depth));
 }
 for(int side=0;side<2;++side){
  auto s=sides[side];
  float positive=s.dmax-s.postMax,negative=s.postMin-s.dmin;
  int sign=positive>negative+eps?1:negative>positive+eps?-1:preferredSign;
  // The previous version assumed x=2/16 (14/16 on the right). That
  // rotates around the post EDGE, not its center, exposing a gap.
  float w=(s.wmin+s.wmax)*.5f;
  if(s.wmax<s.wmin||s.wmax-s.wmin>.25f||w<0.f||w>1.f)w=side?15.f/16:1.f/16;
  Vec p{.5f,.5f,.5f};p.at(widthAxis)=w;p.at(depth)=(s.postMin+s.postMax)*.5f;
  out.hinge[side]={p,widthAxis,depth,-halfPi*float(sign)*(side?-1.f:1.f)};
 }
 // A root cap can be exactly on the post boundary, so it has no outside
 // extent. If it shares an actual edge with a moving face and is shorter
 // than the upright post, attach it to that same rigid leaf.
 const auto exterior=out.leaf;
 for(size_t i=0;i<boxes.size();++i){
  if(out.leaf[i]>=0)continue;
  auto b=boxes[i];if(across(b))continue;
  int side=sideOf(b);auto s=sides[side];
  float d=b.lo.at(depth),height=b.hi.y-b.lo.y;
  if(b.hi.at(depth)-d>eps||height<eps||height>=std::max(.42f,s.postHeight)-eps)continue;
  if(b.hi.at(widthAxis)-b.lo.at(widthAxis)<eps)continue;
  if(std::abs(d-s.postMin)>eps&&std::abs(d-s.postMax)>eps)continue;
  if(b.lo.at(widthAxis)<s.wmin-eps||b.hi.at(widthAxis)>s.wmax+eps)continue;
  for(size_t j=0;j<quads.size();++j)if(exterior[j]==side){
   unsigned shared=0;
   for(auto v:quads[i].vertices)for(auto u:quads[j].vertices)
    if(std::abs(v.x-u.x)<eps&&std::abs(v.y-u.y)<eps&&std::abs(v.z-u.z)<eps){++shared;break;}
   if(shared>=2){out.leaf[i]=int8_t(side);break;}
  }
 }
 return out;
}
}
