"""Make haloce_gpu.exe (shipped as haloce.exe) from Halo Custom Edition 1.0.10's haloce.exe.

Usage:  python patch_haloce_gpu.py <haloce.exe> <haloce_gpu.exe>

Adds one small data section, ".gpu", at the end of the exe. It exports two values that laptop graphics
drivers look for in a game's exe so it runs on the fast (discrete) GPU:
    NvOptimusEnablement = 1, AmdPowerXpressRequestHighPerformance = 1
Only the PE header is updated (section count, image size, export table address, the new section's
header). No game code or data is changed. The input and output are checked against known hashes.
"""
import hashlib
STOCK_SHA256="363c65dd97d414f3cb867c1bf13dfa67c99f938094d856f6706f954aa9b60403"
RESULT_SHA256="15a7f56213e9b2156dba5fdba0de50d4eb1c7efb74e39b9d27bed094e621db5b"
import struct,sys
if len(sys.argv)!=3: sys.exit(__doc__)
src,dst=sys.argv[1],sys.argv[2]
D=bytearray(open(src,'rb').read())
if hashlib.sha256(D).hexdigest()!=STOCK_SHA256: sys.exit('Input is not the expected haloce.exe (Halo CE 1.0.10, 2,404,352 bytes)')
pe=struct.unpack_from('<I',D,0x3c)[0]; assert D[pe:pe+4]==b'PE\0\0'
machine,nsec,_,_,_,optsz,chars=struct.unpack_from('<HHIIIHH',D,pe+4)
opt=pe+24; magic=struct.unpack_from('<H',D,opt)[0]; assert magic==0x10b and machine==0x14c
salign,falign=struct.unpack_from('<II',D,opt+32)
size_image,size_hdrs=struct.unpack_from('<II',D,opt+56)
nrva=struct.unpack_from('<I',D,opt+92)[0]
exp_rva,exp_size=struct.unpack_from('<II',D,opt+96)
sec=opt+optsz
secs=[]
for i in range(nsec):
    o=sec+40*i; name=D[o:o+8].rstrip(b'\0').decode(); vs,va,rs,ro=struct.unpack_from('<IIII',D,o+8); ch=struct.unpack_from('<I',D,o+36)[0]; secs.append((name,va,vs,ro,rs,ch))
print('sections',[(s[0],hex(s[1]),hex(s[2]),hex(s[3]),hex(s[4]),hex(s[5])) for s in secs])
print('chars',hex(chars),'salign',hex(salign),'falign',hex(falign),'size_image',hex(size_image),'hdrs',hex(size_hdrs),'export',hex(exp_rva),exp_size,'filelen',hex(len(D)),'dirs',nrva)
assert exp_rva==0 and exp_size==0, 'already has exports'
newhdr=sec+40*nsec
first_raw=min(s[3] for s in secs if s[3])
assert newhdr+40<=first_raw and not any(D[newhdr:newhdr+40]), 'no room for a section header'
last=max(secs,key=lambda s:s[1])
up=lambda v,a:(v+a-1)//a*a
new_va=up(last[1]+max(last[2],last[4]),salign)
assert new_va==size_image, (hex(new_va),hex(size_image))
end_raw=max(s[3]+s[4] for s in secs)
assert end_raw==len(D), ('data after last section (overlay)',hex(end_raw),hex(len(D)))
new_ro=up(len(D),falign)
# build section content
names=[b'AmdPowerXpressRequestHighPerformance',b'NvOptimusEnablement']
buf=bytearray()
def put(b):
    o=len(buf); buf.extend(b); return o
put(b'\0'*40)                      # export directory
o_funcs=put(b'\0'*8)
o_names=put(b'\0'*8)
o_ords=put(struct.pack('<HH',0,1))
o_dll=put(b'haloce.exe\0')
noffs=[put(n+b'\0') for n in names]
exp_len=len(buf)                   # export data ends here; the variables sit after it so they are not read as forwarders
put(b'\0'*(16+(-len(buf)%16)))
o_vars=put(struct.pack('<II',1,1)) # NvOptimusEnablement / AmdPowerXpressRequestHighPerformance = 1
struct.pack_into('<II',buf,o_funcs,new_va+o_vars,new_va+o_vars+4)
struct.pack_into('<II',buf,o_names,new_va+noffs[0],new_va+noffs[1])
struct.pack_into('<IIHHIIIIIII',buf,0, 0,0,0,0, new_va+o_dll, 1, 2,2, new_va+o_funcs,new_va+o_names,new_va+o_ords)
vsize=len(buf)
raw=bytes(buf)+b'\0'*(up(vsize,falign)-vsize)
D.extend(b'\0'*(new_ro-len(D))); D.extend(raw)
struct.pack_into('<8sIIIIIIHHI',D,newhdr,b'.gpu',vsize,new_va,len(raw),new_ro,0,0,0,0,0x40000040)  # initialized data, readable
struct.pack_into('<H',D,pe+6,nsec+1)
struct.pack_into('<I',D,opt+56,up(new_va+vsize,salign))
struct.pack_into('<II',D,opt+96,new_va,exp_len)
open(dst,'wb').write(D)
h=hashlib.sha256(D).hexdigest(); print('output sha256',h,'(matches SPV3.4)' if h==RESULT_SHA256 else '(DOES NOT match SPV3.4)')
print('new section .gpu at rva',hex(new_va),'file',hex(new_ro),'vsize',vsize,'new size',len(D))
