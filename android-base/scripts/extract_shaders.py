#!/usr/bin/env python3
"""Extrae TODOS los programas GXP de tu copia de God of War Collection (PCSA00126), sin jugar.
Estan en los ejecutables ya descifrados (gow1.elf / gow2.elf): bloques gzip con formato EFCT (archivos .cfx), mas algunos
sueltos; el selector de juego lleva otros en System.psarc -> Shaders.Zip. Los .gxp son derivados del juego: no publicarlos.
    python3 -I extract_shaders.py salida gow1.elf gow2.elf [--system System.psarc] [--ref shaders.pak]"""
import io,os,struct,sys,zlib,zipfile
from multiprocessing import Pool
def fnv(b):
    h=0xCBF29CE484222325
    for c in b: h=((h^c)*0x100000001B3)&0xFFFFFFFFFFFFFFFF
    return h
def gxps(d):
    q=d.find(b'GXP\0')
    while q>=0:
        if q+12<=len(d):
            s=struct.unpack_from('<I',d,q+8)[0]
            if 0x40<=s<=len(d)-q: yield d[q:q+s]
        q=d.find(b'GXP\0',q+4)
def gzips(E):
    p=E.find(b'\x1f\x8b\x08')
    while p>=0:
        try:
            z=zlib.decompressobj(31); o=z.decompress(E[p:])
            if z.eof: yield o
        except zlib.error: pass
        p=E.find(b'\x1f\x8b\x08',p+3)
def psarc_file(path,want):
    f=open(path,'rb'); _,_,_,tl,es,n,bs,_=struct.unpack('>4sI4sIIIII',f.read(32)); toc=f.read(tl-32); w=2 if bs<=65536 else 3
    zs=toc[n*es:]; Z=[int.from_bytes(zs[i:i+w],'big') for i in range(0,len(zs),w)]
    def get(i):
        e=toc[i*es:(i+1)*es]; bi=int.from_bytes(e[16:20],'big'); size=int.from_bytes(e[20:25],'big'); f.seek(int.from_bytes(e[25:30],'big')); o=bytearray()
        while len(o)<size:
            r=f.read(Z[bi] or bs); bi+=1
            try: o+=zlib.decompress(r)
            except zlib.error: o+=r
        return bytes(o[:size])
    names=get(0).decode('utf-8','replace').split('\n')
    return next((get(i+1) for i,x in enumerate(names) if x.strip().lower().endswith(want)),b'')
EXPECTED=10060
if __name__=='__main__':
    a=sys.argv[1:]; opt={}
    for k in('--system','--ref'):
        if k in a: i=a.index(k); opt[k]=a[i+1]; del a[i:i+2]
    out=a[0]; B=set(); os.makedirs(out,exist_ok=True)
    for p in a[1:]:
        E=open(p,'rb').read(); m=set(gxps(E))
        for o in gzips(E): m.update(gxps(o))
        print(os.path.basename(p),len(m),'programas',flush=True); B|=m
    if '--system' in opt:
        m=set()
        data=psarc_file(opt['--system'],'shaders.zip')
        if data:
            z=zipfile.ZipFile(io.BytesIO(data))
            for n in z.namelist(): m.update(gxps(z.read(n)))
        print('System.psarc',len(m),'programas'); B|=m
    B=sorted(B)
    with Pool() as pool: H=dict(zip(pool.map(fnv,B,chunksize=64),B))
    for h,b in H.items(): open(os.path.join(out,'%016x.gxp'%h),'wb').write(b)
    print('total unicos',len(H))
    # PCSA00126 completo (gow1 + gow2 + System.psarc) da 10060
    if len(H)!=EXPECTED:
        print(f'AVISO: se esperaban {EXPECTED} programas GXP y han salido {len(H)}. Faltara algun ejecutable o es otra version '
              'del juego: puede faltar imagen (rescate: build.sh shaders <shaders/miss de la SD>).')
    if '--ref' in opt:
        d=open(opt['--ref'],'rb').read(); n=struct.unpack_from('<I',d,8)[0]
        R={int(struct.unpack_from('<28s',d,12+40*i)[0].split(b'.')[0],16) for i in range(n)}
        print(f"referencia {len(R)} | cubiertos {len(R&H.keys())} ({100*len(R&H.keys())/len(R):.2f} %) | faltan {len(R-H.keys())} | de mas {len(H.keys()-R)}",['%016x'%x for x in sorted(R-H.keys())[:6]])
