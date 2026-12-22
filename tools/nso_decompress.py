#!/usr/bin/env python3
import struct,sys
def lz4_block(src,dst_len):
    dst=bytearray(); i=0; n=len(src)
    while i<n and len(dst)<dst_len:
        tok=src[i]; i+=1
        ll=tok>>4
        if ll==15:
            while True:
                b=src[i]; i+=1; ll+=b
                if b!=255: break
        dst+=src[i:i+ll]; i+=ll
        if i>=n or len(dst)>=dst_len: break
        off=src[i]|(src[i+1]<<8); i+=2
        ml=tok&0xF
        if ml==15:
            while True:
                b=src[i]; i+=1; ml+=b
                if b!=255: break
        ml+=4
        pos=len(dst)-off
        if off>=ml: dst+=dst[pos:pos+ml]
        else:
            for j in range(ml): dst.append(dst[pos+j])
    return bytes(dst)
def decompress(path,out):
    d=open(path,'rb').read()
    csz=struct.unpack_from('<III',d,0x60)
    segs=[]
    for i in range(3):
        fo,mo,dsz=struct.unpack_from('<III',d,0x10+16*i)
        segs.append((fo,mo,dsz))
    outb=bytearray(0x100)
    # layout plat: file = mem+0x100
    for (fo,mo,dsz),c in zip(segs,csz):
        end=max(len(outb),mo+0x100)
        outb+=b'\0'*(end-len(outb))
        cz=d[fo:fo+c] if 'compress' else None
        comp = struct.unpack_from('<I',d,0xC)[0]>>i&1
        if comp:
            data=lz4_block(d[fo:fo+c],dsz)
        else:
            data=d[fo:fo+dsz]
        assert len(data)==dsz, f'{path}: seg {i} {len(data)}!={dsz}'
        outb[mo+0x100:mo+0x100+dsz]=data
    open(out,'wb').write(bytes(outb))
    print(f'{out}: {len(outb)} octets')
if __name__=='__main__':
    decompress(sys.argv[1],sys.argv[2])
