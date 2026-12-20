#!/usr/bin/env python3
import sys,json,hashlib
from pathlib import Path
import numpy as np
from elf_reader import ELF
e=ELF(sys.argv[1])
root=Path(__file__).resolve().parents[1]
targets={
 'Changed':0x9f55564,'Dirty':0x9f54768,'CoordinatorTick':0x9f57318,'CoordinatorDtor':0x9f541dc,
 'ChunkBuild':0x9f4f120,'TessSetRegion':0xa00f84c,'TessellateAll':0xa0169cc,'PipelineUseNew':0xa00d864,
 'Outline':0x103a61e0,
 'OccluderUpdate':0xa00d95c,'TessFlat':0xa012170,'TessAO':0xa010110,'Tessellate':0xa00fc14,
}
def wordmask(w):
 # Wildcard PC-relative and immediate operands, retaining opcode/register anchors.
 for a,b,k in [(0x7c000000,0x14000000,0xfc000000),(0x1f000000,0x10000000,0x9f00001f),(0xff000010,0x54000000,0xff00001f),(0x7e000000,0x34000000,0xff00001f),(0x7e000000,0x36000000,0xfff8001f),(0x3b000000,0x18000000,0xff00001f),(0x7f000000,0x11000000,0xffc003ff),(0x3b000000,0x39000000,0xffc003ff),(0x3a000000,0x28000000,0xffc003ff)]:
  if w&a==b:return sum(15<<i for i in range(0,32,4) if k&(15<<i)==15<<i)
 return 0xffffffff
patterns=[]
for name,addr in targets.items():
 assert e.fn(addr)[0]==addr,(name,e.fn(addr))
 for n in [12,16,24,32,40,64,96]:
  # DimensionId's short thunk is anchored to its following neighboring entries.
  words=[(int(w)&wordmask(int(w)),wordmask(int(w))) for w in e.words(addr,n)]
  order=sorted(range(n),key=lambda i:words[i][1].bit_count(),reverse=True)
  i=order[0];v,m=words[i];hits=np.flatnonzero((e.text&m)==v)-i
  hits=hits[(hits>=0)&(hits+n<=len(e.text))]
  for i in order[1:]:
   v,m=words[i];hits=hits[(e.text[hits+i]&m)==v]
   if len(hits)<=1:
    # still check all later words; no premature break
    pass
  if len(hits)==1 and e.va+4*int(hits[0])==addr:break
 else:raise Exception(f'no unique signature {name}')
 sig=' '.join(''.join(f'{(v>>s)&15:X}' if m&(15<<s)==15<<s else '?' for s in (b+4,b)) for v,m in words for b in range(0,32,8))
 patterns.append(dict(name=name,rva=hex(addr),pattern=sig,aligned_text_matches=1,words=n))
 print(name,hex(addr),n,sig,flush=True)
(root/'evidence/signatures.json').write_text(json.dumps(patterns,indent=2)+'\n')
(root/'src/android/signatures.inc').write_text('\n'.join(f'{{"{p["name"]}",{p["rva"]},"{p["pattern"]}"}},' for p in patterns)+'\n')
