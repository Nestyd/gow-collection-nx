"""Redirige las llamadas a las funciones calientes hacia los interruptores arc_hot_* de arc_hot.c, cambiando solo el
nombre en la misma línea: no se mueven líneas, así el perfil PGO del resto de funciones sigue valiendo.
Termina con error si alguna función no se puede redirigir (si no, las versiones a mano quedarían inertes).
    python -I redirect.py <gen>/gow1"""
import glob, os, re, shutil, sys

d = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
names = {a: f'arc_{a}t_sub_{a}_t' for a in ('81118b58', '8110e65c', '810b31ce', '810b354e')}
hot = open(os.path.join(here, 'arc_hot.c'), encoding='utf-8').read()
table = {a: 0 for a in names}
calls = {a: 0 for a in names}
files = sorted(glob.glob(os.path.join(d, 'arc_funcs_*.c'))) + [os.path.join(d, 'arc_table.c')]
out = {}
for p in files:
    s = o = open(p, encoding='utf-8', newline='').read()
    for a, n in names.items():
        if f'arc_hot_{a}' in s:
            sys.exit(f'redirect: {p} ya estaba redirigido')
        if p.endswith('arc_table.c'):
            s, k = re.subn(r'(\{0x%08xu?, )%s\b' % (int(a, 16) | 1, n), r'\1arc_hot_%s' % a, s)
            table[a] += k
        else:
            s, k = re.subn(r'\b%s\(ctx\)(?!\s*\{)' % n, 'arc_hot_%s(ctx)' % a, s)
            calls[a] += k
    if s != o:
        assert s.count('\n') == o.count('\n')
        out[p] = s
for a, n in names.items():
    if table[a] != 1:
        sys.exit(f'redirect: {n}: {table[a]} entradas en arc_table.c (se esperaba 1). ¿Otra versión del juego o del recompilador?')
    if f'void arc_hot_{a}(arc_ctx *ctx)' not in hot:
        sys.exit(f'redirect: arc_hot.c no define arc_hot_{a}')
for p, s in out.items():
    open(p, 'w', encoding='utf-8', newline='').write(s)
h = os.path.join(d, 'arc_funcs.h')
s = open(h, encoding='utf-8', newline='').read()
s += ''.join(f'void arc_hot_{a}(arc_ctx *ctx);   /* arc_hot.c */\n' for a in names)
open(h, 'w', encoding='utf-8', newline='').write(s)
shutil.copy(os.path.join(here, 'arc_hot.c'), os.path.join(d, 'arc_hot.c'))
print('redirigidas:', ', '.join(f'{a} (tabla {table[a]}, llamadas directas {calls[a]})' for a in names))
