import struct
def remap(code, mapping):
    _,defs0,_=_scan(code,{})
    mapping={k:v for k,v in mapping.items() if k not in defs0}
    return _scan(code,mapping)
def _scan(code, mapping):
    """Return new bytecode with constant registers renumbered per mapping {old:new}; also returns list of def'd regs."""
    w=list(struct.unpack('<%dI'%(len(code)//4),code)); i=1; defs=[]; hits=0
    while i<len(w):
        t=w[i]
        if t==0xFFFF: break
        op=t&0xFFFF
        if op==0xFFFE: i+=1+((t>>16)&0x7FFF); continue
        ln=(t>>24)&0xF
        params=list(range(i+1,i+1+ln))
        if op==0x1F: params=params[1:2]          # dcl: usage token, dst
        elif op in (0x51,0x30,0x2F): params=params[:1]   # def/defi/defb: dst only
        for j in params:
            a=w[j]; rt=((a>>28)&7)|((a>>8)&0x18)
            assert not (a & 0x2000), 'relative addressing'
            if rt==2:
                r=a&0x7FF
                if op in (0x51,0x30,0x2F): defs.append(r); continue
                if r in mapping: w[j]=(a&~0x7FF)|mapping[r]; hits+=1
        i+=1+ln
    return struct.pack('<%dI'%len(w),*w), defs, hits
