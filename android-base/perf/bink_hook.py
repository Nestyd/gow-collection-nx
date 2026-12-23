"""Tras BinkOpen (una sola llamada en cada juego) guarda el HBINK en arc_bink_open, en la misma linea: el PGO sigue valiendo.
    python -I hot/bink_hook.py gen/gow1"""
import glob,os,re,sys
d=sys.argv[1]; a={'gow1':'8113f7ee','gow2':'811782aa'}[os.path.basename(os.path.normpath(d))]; c=f'arc_{a}t_sub_{a}_t(ctx);'; n=0
for p in glob.glob(os.path.join(d,'arc_funcs_*.c')):
    s=open(p,encoding='utf-8',newline='').read()
    if c in s:
        assert 'arc_bink_open' not in s,p+': ya enganchado'
        n+=s.count(c); open(p,'w',encoding='utf-8',newline='').write(s.replace(c,c+' arc_bink_open = ctx->r[0];'))
assert n==1,n
h=os.path.join(d,'arc_funcs.h'); s=open(h,encoding='utf-8',newline='').read()
open(h,'w',encoding='utf-8',newline='').write(s+'extern volatile uint32_t arc_bink_open; /* HBINK del ultimo BinkOpen (nx_platform.cpp) */\n'); print('enganchado',a)
