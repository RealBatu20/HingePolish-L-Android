import sys,re,struct,mmap,numpy as np
from pathlib import Path
class ELF:
 def __init__(self,path):
  self.f=open(path,'rb');self.mm=mmap.mmap(self.f.fileno(),0,access=mmap.ACCESS_READ)
  _,_,machine,_,_,phoff,shoff,_,_,phents,phnum,shents,shnum,shstr=struct.unpack_from('<16sHHIQQQIHHHHHH',self.mm,0)
  sections=[struct.unpack_from('<IIQQQQIIQQ',self.mm,shoff+i*shents) for i in range(shnum)]
  strings=sections[shstr];names=self.mm[strings[4]:strings[4]+strings[5]]
  self.sec={names[x[0]:].split(b'\0',1)[0].decode():x for x in sections}
  tx=self.sec['.text'];eh=self.sec['.eh_frame_hdr']
  assert self.mm[eh[4]:eh[4]+4] == bytes.fromhex('011b033b')
  n=struct.unpack_from('<I',self.mm,eh[4]+8)[0]
  starts=np.frombuffer(self.mm,dtype='<i4',count=n*2,offset=eh[4]+12)[::2].astype(np.int64)+eh[3]
  self.va=tx[3];self.text=np.frombuffer(self.mm,dtype='<u4',count=tx[5]//4,offset=tx[4]);self.starts=np.unique(starts[(starts>=tx[3])&(starts<tx[3]+tx[5])]);self.si=(self.starts-self.va)//4
 def fn(self,va):
  i=np.searchsorted(self.starts,va,side='right')-1
  if i<0:return None
  start=int(self.starts[i]);end=int(self.starts[i+1]) if i+1<len(self.starts) else self.va+4*len(self.text)
  return start,end
 def words(self,va,n):
  ix=(va-self.va)//4
  return self.text[ix:ix+n]
def norm(x):
 w=x.copy()
 # Ignore PC-relative immediate fields only, not register fields or stack offsets
 for mask,val,keep in [(0x7c000000,0x14000000,0xfc000000),(0x1f000000,0x10000000,0x9f00001f),(0xff000010,0x54000000,0xff00001f),(0x7e000000,0x34000000,0xff00001f),(0x7e000000,0x36000000,0xfff8001f),(0x3b000000,0x18000000,0xff00001f)]:
  sel=(w&mask)==val;w[sel]&=keep
 # ADD/SUB immediate and LDR/STR unsigned immediate, addresses can change after ADRP; remove immediate but preserve reg fields.
 for mask,val,keep in [(0x7f000000,0x11000000,0xffc003ff),(0x3b000000,0x39000000,0xffc003ff)]:
  sel=(w&mask)==val;w[sel]&=keep
 return w

