constexpr unsigned char build[]{0xfe,0x42,0xaf,0x05,0x77,0x97,0x17,0x40,0xc9,0x2f,0xf1,0x8c,0xd3,0x29,0x78,0xef,0x42,0x87,0xd8,0x24};
struct Signature {const char* name;uintptr_t rva;const char* bytes;};
constexpr Signature signatures[]{
#include "signatures.inc"
};
void log(const char* m){__android_log_print(ANDROID_LOG_INFO,"HingePolish","%s",m);}
void warn(const char* m){__android_log_print(ANDROID_LOG_WARN,"HingePolish","%s",m);}
template<class T>T field(const void* p,size_t off){T v{};if(p)std::memcpy(&v,static_cast<const char*>(p)+off,sizeof(T));return v;}
struct Module {uintptr_t base=0;const ElfW(Phdr)* ph=nullptr;size_t count=0;bool exact=false;};
bool inside(const Module&m,uintptr_t r,size_t size,int flags){
 for(size_t i=0;i<m.count;i++){auto &p=m.ph[i];if(p.p_type==PT_LOAD&&(p.p_flags&flags)==static_cast<unsigned>(flags)&&r>=p.p_vaddr&&r-p.p_vaddr<=p.p_memsz&&size<=p.p_memsz-(r-p.p_vaddr))return true;}
 return false;
}
int findModule(dl_phdr_info* i,size_t,void* raw){
 const char* name=i->dlpi_name?strrchr(i->dlpi_name,'/'):nullptr;
 name=name?name+1:i->dlpi_name;
 if(!name||strcmp(name,"libminecraftpe.so"))return 0;
 auto &m=*static_cast<Module*>(raw);m={i->dlpi_addr,i->dlpi_phdr,i->dlpi_phnum,false};
 for(size_t j=0;j<m.count;j++){
  auto &p=m.ph[j];if(p.p_type!=PT_NOTE||!inside(m,p.p_vaddr,p.p_memsz,PF_R))continue;
  auto *ptr=reinterpret_cast<const uint8_t*>(m.base+p.p_vaddr);
  size_t off=0;
  while(off+sizeof(ElfW(Nhdr))<=p.p_memsz){
   auto n=field<ElfW(Nhdr)>(ptr,off);off+=sizeof(n);
   size_t ns=(size_t(n.n_namesz)+3)&~size_t(3),ds=(size_t(n.n_descsz)+3)&~size_t(3);
   if(ns>p.p_memsz-off||ds>p.p_memsz-off-ns)break;
   if(n.n_type==NT_GNU_BUILD_ID&&n.n_namesz==4&&n.n_descsz==sizeof(build)&&!memcmp(ptr+off,"GNU",4)&&!memcmp(ptr+off+ns,build,sizeof(build)))m.exact=true;
   off+=ns+ds;
  }
 }
 return 1;
}
int nibble(char c){if(c=='?')return -1;return c<='9'?c-'0':c-'A'+10;}
void* resolve(const Module&m,std::string_view name){
 if(!m.exact){__android_log_print(ANDROID_LOG_WARN,"HingePolish","No exact build for %.*s",int(name.size()),name.data());return nullptr;}
 for(auto& s:signatures)if(name==s.name){
  size_t n=(strlen(s.bytes)+1)/3;if(!inside(m,s.rva,n,PF_R|PF_X)){__android_log_print(ANDROID_LOG_WARN,"HingePolish","ABI range failed: %s RVA 0x%lx",s.name,(unsigned long)s.rva);return nullptr;}
  auto *p=reinterpret_cast<const uint8_t*>(m.base+s.rva);
  for(size_t j=0;j<n;j++){int a=nibble(s.bytes[j*3]),b=nibble(s.bytes[j*3+1]);if((a>=0&&a!=(p[j]>>4))||(b>=0&&b!=(p[j]&15))){__android_log_print(ANDROID_LOG_WARN,"HingePolish","ABI signature mismatch: %s RVA 0x%lx byte %zu",s.name,(unsigned long)s.rva,j);return nullptr;}}
  return reinterpret_cast<void*>(m.base+s.rva);
 }
 __android_log_print(ANDROID_LOG_WARN,"HingePolish","Unknown ABI target %.*s",int(name.size()),name.data());
 return nullptr;
}
