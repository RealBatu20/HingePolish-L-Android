#include "hp/hinge.hpp"
#include <pl/Mod.hpp>
#include <pl/memory/Hook.hpp>
#include <android/log.h>
#include <link.h>
#include <elf.h>
#include <cstring>
#include <atomic>
#include <array>
#include <chrono>
#include <mutex>
#include <vector>
#include <string_view>
using namespace hp;
namespace {
#include "guard.inc"
using Time=std::chrono::steady_clock::time_point;
using Clock=std::chrono::steady_clock;
using Change=void(*)(void*,void*,const Pos*,uintptr_t,const void*,const void*,uintptr_t,uintptr_t,bool);
using Dirty=void(*)(void*,const Pos*,const Pos*,bool,bool,bool);
using Tick=void(*)(void*);
using Chunk=void(*)(void*,const void*,uint32_t,uint32_t,uint32_t,const void*);
using SetRegion=void(*)(void*,void*);
using Tess=bool(*)(void*,void*,const void*,const Pos*,uint32_t);
using Inner=bool(*)(void*,void*,const void*,const Pos*,uint64_t,const void*);
using Update=void(*)(void*,const void*,const Pos*,const Box*,uint8_t);
using Flat=bool(*)(void*,void*,const void*,const Pos*,const void*,const void*,uint64_t,int);
using AO=bool(*)(void*,void*,const void*,Pos,const void*,const void*,uint64_t,int);
using Pipeline=bool(*)(const void*,bool);
using Outline=const Box*(*)(const void*,void*,const Pos*,Box*);
using Get=const void*(*)(void*,const Pos*);
using Dim=int(*)(void*);
Change originalChange{};Dirty dirty{};Tick originalTick{},originalDtor{};
Chunk originalChunk{};SetRegion originalRegion{};Tess originalTess{};Pipeline originalPipeline{};Outline outline{};
Inner originalInner{};Update originalUpdate{};Flat originalFlat{};AO originalAO{};
Module game;std::atomic<bool> enabled{false};
std::vector<pl::memory::HookHandle> hooks;
std::mutex mutex;
constexpr auto duration=std::chrono::milliseconds(320);
constexpr auto refresh=std::chrono::milliseconds(32);
constexpr auto settle=std::chrono::milliseconds(150);
constexpr size_t limit=128;
uint64_t nameHash(std::string_view s){uint64_t h=0xcbf29ce484222325ull;for(unsigned char c:s){h*=0x100000001b3ull;h^=c;}return h;}
const void* type(const void* b){return field<const void*>(b,104);}
std::string_view name(const void* b){
 auto t=type(b);if(!t)return {};
 auto tag=field<uint8_t>(t,216);auto p=static_cast<const char*>(t)+217;size_t n=tag>>1;
 if(tag&1){n=field<size_t>(t,224);p=field<const char*>(t,232);}
 if(!p||!n||n>128)return {};std::string_view s(p,n);
 return nameHash(s)==field<uint64_t>(t,208)?s:std::string_view{};
}
bool safe(Pos p){return p.x>=-30000000&&p.x<=30000000&&p.z>=-30000000&&p.z<=30000000&&p.y>=-2048&&p.y<=2048;}
template<typename F> F virt(void* obj,int index){
 if(!obj)return nullptr;auto vt=field<const uintptr_t*>(obj,0);if(!vt)return nullptr;
 auto a=vt[index];if(a<game.base||!inside(game,a-game.base,4,PF_X))return nullptr;
 return reinterpret_cast<F>(a);
}
int dimension(void* src){auto f=virt<Dim>(src,19);return f?f(src):INT32_MIN;}
const void* get(void* src,Pos p){auto f=virt<Get>(src,2);return f?f(src,&p):nullptr;}
uint16_t data(const void* b){return field<uint16_t>(b,304);}
bool openBit(Kind k,uint16_t d){return d&(k==Kind::Trapdoor?8:4);}
std::optional<Box> bounds(const void* b,void* source,Pos p){
 Box buf{};auto r=outline(b,source,&p,&buf);if(!r)return {};Box v=*r;
 if(!finite(v.lo)||!finite(v.hi))return {};
 float pos[3]{float(p.x),float(p.y),float(p.z)};
 for(int i=0;i<3;i++){
  if(v.lo.at(i)>=pos[i]-.011f&&v.hi.at(i)<=pos[i]+1.51f){v.lo.at(i)-=pos[i];v.hi.at(i)-=pos[i];}
  if(v.lo.at(i)<-.05f||v.hi.at(i)>1.55f||v.hi.at(i)-v.lo.at(i)<.01f)return {};
 }
 return v;
}
struct Animation{
 void* owner{};int dim{};Pos pos{};const void* material{};const void* gateOpen{};
 Kind kind{};bool targetOpen{};Hinge transform{};int widthAxis{},swingSign{};
 float start{},end{};Time began{},next{};
 float sample(Time now)const{return blend(start,end,float(std::chrono::duration<double>(now-began).count()/std::chrono::duration<double>(duration).count()));}
};
std::vector<Animation> animations;
void record(Animation item,Time now){
 auto it=std::find_if(animations.begin(),animations.end(),[&](auto& a){return a.owner==item.owner&&a.pos==item.pos;});
 if(it!=animations.end()){
  if(it->material==item.material){
   if(it->targetOpen==item.targetOpen)return;
   item.start=it->sample(now);
  }
  *it=item;
 }else if(animations.size()<limit)animations.push_back(item);
}
void eraseCell(void* owner,Pos p){
 std::erase_if(animations,[&](const auto& a){return a.owner==owner&&a.pos==p;});
}
void changed(void* owner,void* source,const Pos* pos,uintptr_t layer,const void* a,const void* b,uintptr_t f,uintptr_t sync,bool silent){
 // The listener's source already contains the new immutable permutation.
 // Inspect only; no block setters, packets, interaction, or physics hooks.
 if(enabled.load()&&pos&&safe(*pos)&&a&&b&&a!=b&&!silent){
  auto k=kind(name(a));auto current=get(source,*pos);
  const void* next=current==a?a:current==b?b:nullptr;
  const void* previous=next==a?b:a;
  if(k!=Kind::None&&next&&type(a)==type(b)){
   auto d=data(next),old=data(previous);
   if(!(k==Kind::Door&&((d|old)&8))&&openBit(k,d)!=openBit(k,old)){
    auto now=Clock::now();auto dim=dimension(source);
    Animation item{owner,dim,*pos,type(next),nullptr,k,openBit(k,d),{},0,0,openBit(k,old)?1.f:0.f,openBit(k,d)?1.f:0.f,now,now};
    bool valid=false;
    if(k==Kind::Gate){
     item.gateOpen=item.targetOpen?next:previous;
     auto shape=bounds(item.targetOpen?previous:next,source,*pos);
     auto facing=data(item.targetOpen?next:previous)&3;
     item.widthAxis=(facing&1)?2:0;
     if(shape){float x=shape->hi.x-shape->lo.x,z=shape->hi.z-shape->lo.z;if(std::abs(x-z)>.3f)item.widthAxis=x>z?0:2;}
     item.swingSign=(facing==0||facing==3)?1:-1;
     valid=true;
    }else{
     auto t=bounds(next,source,*pos),o=bounds(previous,source,*pos);
     if(t&&o){auto h=fromBounds(*t,*o);if(h){item.transform=*h;valid=true;}}
     // Some multipart render definitions resolve the outline from the live
     // lower half. Reconstruct the two canonical plate bounds from legacy bits.
     if(!valid&&k==Kind::Trapdoor){
      auto shape=[&](uint16_t v){Box q{{0,0,0},{1,1,1}};constexpr float th=3.f/16;
       if(v&8){int axis=(v&2)?2:0;bool high=v&1;q.lo.at(axis)=high?1-th:0;q.hi.at(axis)=high?1:th;}
       else {bool high=v&4;q.lo.y=high?1-th:0;q.hi.y=high?1:th;}return q;};
      auto h=fromBounds(shape(d),shape(old));if(h){item.transform=*h;valid=true;}
     }
     if(!valid&&k==Kind::Door){
      auto top=*pos;++top.y;auto upper=get(source,top);
      if(type(upper)==type(next)){
       // Native cardinal direction legacy values: east, south, west, north.
       const int face=d&3;const bool right=data(upper)&1;constexpr float th=3.f/16;
       auto shape=[&](bool opened){Box q{{0,0,0},{1,1,1}};int axis=(face&1)?2:0;bool high=face>=2;
        if(opened){axis=axis==0?2:0;high=((face==1||face==2)^right);}
        q.lo.at(axis)=high?1-th:0;q.hi.at(axis)=high?1:th;return q;};
       auto h=fromBounds(shape(item.targetOpen),shape(!item.targetOpen));if(h){item.transform=*h;valid=true;}
      }
     }
    }
    if(valid&&dim!=INT32_MIN){
     std::lock_guard l(mutex);record(item,now);
     if(k==Kind::Door){++item.pos.y;auto upper=get(source,item.pos);if(type(upper)==item.material)record(item,now);}
    }
   }
  }else if(type(a)!=type(b)){
   std::lock_guard l(mutex);eraseCell(owner,*pos);
  }
 }
 originalChange(owner,source,pos,layer,a,b,f,sync,silent);
}
void tick(void* owner){
 std::array<Pos,limit*7> pending{};size_t n=0;auto now=Clock::now();
 {
  std::lock_guard l(mutex);
  for(auto& a:animations)if(a.owner==owner){
   if(!enabled.load())a.began=now-duration-settle;
   if(now>=a.next||now>=a.began+duration+settle){
    // The moving piece and the neighbor whose face becomes visible
    // can belong to distinct render sections. Deduplicate exact sections.
    auto add=[&](Pos p){p=sectionOrigin(p);for(size_t i=0;i<n;i++)if(pending[i]==p)return;if(n<pending.size())pending[n++]=p;};
    add(a.pos);for(unsigned face=0;face<6;face++)add(neighbor(a.pos,face));
    a.next=now+refresh;
   }
  }
  std::erase_if(animations,[&](auto& a){return a.owner==owner&&now>=a.began+duration+settle;});
 }
 for(size_t i=0;i<n;i++){auto p=pending[i];dirty(owner,&p,&p,true,false,false);}
 originalTick(owner);
}
void dtor(void* owner){{std::lock_guard l(mutex);std::erase_if(animations,[&](auto& a){return a.owner==owner;});}originalDtor(owner);}
struct FaceCell{Pos pos{};const void* material{};unsigned force{};};
struct Section{Pos origin{};void* expected{};std::vector<Animation> entries;std::vector<FaceCell> faces;Time now{};};
thread_local Section* section{};
void chunk(void* builder,const void* job,uint32_t a,uint32_t b,uint32_t c,const void* opts){
 Section local;auto* prev=section;section=nullptr;
 if(enabled.load()&&job){local.origin=field<Pos>(job,56);local.expected=field<void*>(builder,16);if(safe(local.origin)&&local.expected)section=&local;}
 originalChunk(builder,job,a,b,c,opts);section=prev;
}
void region(void* self,void* src){
 originalRegion(self,src);
 if(!section||section->expected!=self)return;
 auto dim=dimension(src);auto now=Clock::now();section->now=now;
 std::lock_guard l(mutex);section->entries.clear();section->faces.clear();
 auto add=[&](Pos p,unsigned force){
  if(!inSection(p,section->origin))return;
  auto material=type(get(src,p));if(!material)return;
  for(auto& f:section->faces)if(f.pos==p){f.force|=force;return;}
  section->faces.push_back({p,material,force});
 };
 for(const auto& a:animations){
  if(a.dim!=dim||now>=a.began+duration)continue;
  // Read only the one-cell halo of this render region.
  auto o=section->origin;auto p=a.pos;
  if(p.x<o.x-1||p.x>o.x+16||p.y<o.y-1||p.y>o.y+16||p.z<o.z-1||p.z>o.z+16)continue;
  if(type(get(src,p))!=a.material)continue;
  if(inSection(p,o))section->entries.push_back(a);
  add(p,allFaces);for(unsigned face=0;face<6;face++)add(neighbor(p,face),1u<<(face^1u));
 }
}
bool pipeline(const void* b,bool modern){
 if(section&&enabled.load())for(auto& f:section->faces)if(type(b)==f.material)return false;
 return originalPipeline(b,modern);
}
struct FaceScope{void* self{};void* mesh{};const void* block{};Pos pos{};unsigned mask{};};
thread_local FaceScope activeFace{};
struct FaceGuard{FaceScope before;FaceGuard(FaceScope s):before(activeFace){activeFace=s;}~FaceGuard(){activeFace=before;}};
unsigned faceMask(void* self,const void* block,const Pos* p){
 if(!enabled.load()||!section||section->expected!=self||!p||!block)return 0;
 for(auto& f:section->faces)if(f.pos==*p&&f.material==type(block))return f.force;
 return 0;
}
unsigned maskFor(void* self,void* mesh,const void* b,const Pos* p){
 if(p&&activeFace.self==self&&activeFace.mesh==mesh&&activeFace.pos==*p&&activeFace.block==b)return activeFace.mask;
 return faceMask(self,b,p);
}
bool inner(void* self,void* mesh,const void* b,const Pos* p,uint64_t faces,const void* air){
 auto m=maskFor(self,mesh,b,p);if(!m||!p)return originalInner(self,mesh,b,p,faces,air);
 FaceGuard g({self,mesh,b,*p,m});return originalInner(self,mesh,b,p,faces|m,air);
}
struct Occluder{uint64_t mask;const void* cache;};
static_assert(sizeof(Occluder)==16);
void occluder(void* self,const void* b,const Pos* p,const Box* box,uint8_t face){
 if(self&&p&&face<6&&activeFace.block==b&&activeFace.pos==*p&&(activeFace.mask&(1u<<face))){
  auto m=field<uint64_t>(self,0)&~(uint64_t(1)<<face);std::memcpy(self,&m,sizeof(m));return;
 }
 originalUpdate(self,b,p,box,face);
}
bool flat(void* self,void* mesh,const void* b,const Pos* p,const void* color,const void* c,uint64_t faces,int variant){
 auto m=maskFor(self,mesh,b,p);if(!m)return originalFlat(self,mesh,b,p,color,c,faces,variant);
 auto copy=c?field<Occluder>(c,0):Occluder{};auto fix=exposed(faces,copy.mask,m);copy.mask=fix.occluded;
 return originalFlat(self,mesh,b,p,color,c?&copy:nullptr,fix.requested,variant);
}
bool ao(void* self,void* mesh,const void* b,Pos p,const void* color,const void* c,uint64_t faces,int variant){
 auto m=maskFor(self,mesh,b,&p);if(!m)return originalAO(self,mesh,b,p,color,c,faces,variant);
 auto copy=c?field<Occluder>(c,0):Occluder{};auto fix=exposed(faces,copy.mask,m);copy.mask=fix.occluded;
 return originalAO(self,mesh,b,p,color,c?&copy:nullptr,fix.requested,variant);
}
template<typename T> struct Range{T* begin;T* end;T* cap;size_t count()const{auto a=reinterpret_cast<uintptr_t>(begin),b=reinterpret_cast<uintptr_t>(end);return a&&b>=a&&(b-a)%sizeof(T)==0&&(b-a)<=64*1024*1024?(b-a)/sizeof(T):0;}};
struct Normal{Vec xyz;float w;};
bool tess(void* self,void* mesh,const void* block,const Pos* pos,uint32_t flags){
 if(!section||section->expected!=self||!pos||!enabled.load())return originalTess(self,mesh,block,pos,flags);
 const Animation* anim=nullptr;for(auto& a:section->entries)if(a.pos==*pos&&a.material==type(block)){anim=&a;break;}
 auto renderBlock=anim&&anim->kind==Kind::Gate?anim->gateOpen:block;
 auto m=faceMask(self,block,pos);
 FaceGuard g({self,mesh,renderBlock,*pos,m});
 if(!anim)return originalTess(self,mesh,block,pos,flags);
 auto a=*anim;float progress=a.sample(section->now);
 auto o=section->origin;Vec shift{float(pos->x-o.x),float(pos->y-o.y),float(pos->z-o.z)};
 auto before=field<Range<Vec>>(mesh,16).count();auto normalBefore=field<Range<Normal>>(mesh,40).count();
 bool result=originalTess(self,mesh,renderBlock,pos,flags);
 auto points=field<Range<Vec>>(mesh,16);auto normals=field<Range<Normal>>(mesh,40);
 auto count=points.count();if(count<=before||count-before>8192)return result;
 bool hasNormals=normals.count()>=normalBefore&&normals.count()-normalBefore==count-before;
 auto local=[&](Vec v){return Vec{v.x-shift.x,v.y-shift.y,v.z-shift.z};};
 // Native tessellator position stream contains final section-relative floats.
 for(size_t i=before;i<count;i++){auto v=local(points.begin[i]);if(!finite(v)||v.x<-.5f||v.x>1.5f||v.y<-.5f||v.y>1.6f||v.z<-.5f||v.z>1.5f)return result;}
 auto apply=[&](size_t i,Hinge h,float amount){auto v=rotate(local(points.begin[i]),h,amount);points.begin[i]={v.x+shift.x,v.y+shift.y,v.z+shift.z};if(hasNormals)normals.begin[normalBefore+i-before].xyz=rotate(normals.begin[normalBefore+i-before].xyz,h,amount,true);};
 if(a.kind==Kind::Gate){
  if((count-before)%4)return result;
  std::vector<GateQuad> quads;quads.reserve((count-before)/4);
  for(size_t i=before;i<count;i+=4)
   quads.push_back({{local(points.begin[i]),local(points.begin[i+1]),local(points.begin[i+2]),local(points.begin[i+3])}});
  const auto plan=gateMesh(quads,a.widthAxis,a.swingSign);
  for(size_t q=0;q<quads.size();++q)if(plan.leaf[q]>=0)
   for(size_t j=before+q*4;j<before+q*4+4;++j)apply(j,plan.hinge[plan.leaf[q]],1-progress);
 }else{float amount=a.targetOpen?1-progress:progress;for(size_t i=before;i<count;i++)apply(i,a.transform,amount);}
 return result;
}
template<typename F>bool install(const char* name,F detour,F& orig){
 auto address=resolve(game,name);if(!address)return false;
 hooks.emplace_back(address,reinterpret_cast<void*>(detour),reinterpret_cast<void**>(&orig));return hooks.back().installed();
}
struct Mod{
 bool load(pl::mod::ModContext&){
  dl_iterate_phdr(findModule,&game);if(!game.exact){warn("Unsupported Minecraft executable; native visuals left unchanged");return false;}
  dirty=reinterpret_cast<Dirty>(resolve(game,"Dirty"));outline=reinterpret_cast<Outline>(resolve(game,"Outline"));
  if(!dirty||!outline)return false;
  hooks.reserve(11);animations.reserve(limit);
  if(!install("CoordinatorDtor",dtor,originalDtor)||!install("CoordinatorTick",tick,originalTick)||!install("Changed",changed,originalChange)||!install("ChunkBuild",chunk,originalChunk)||!install("TessSetRegion",region,originalRegion)||!install("PipelineUseNew",pipeline,originalPipeline)||!install("TessellateAll",tess,originalTess)||!install("Tessellate",inner,originalInner)||!install("OccluderUpdate",occluder,originalUpdate)||!install("TessFlat",flat,originalFlat)||!install("TessAO",ao,originalAO)){hooks.clear();warn("Unable to activate validated native render hooks");return false;}
  log("HingePolish loaded; render-only animation");return true;
 }
 bool enable(){enabled=true;return true;}
 bool disable(){enabled=false;return true;}
 bool unload(){enabled=false;hooks.clear();std::lock_guard l(mutex);animations.clear();return true;}
};
}
PL_REGISTER_MOD(Mod,Mod{})
