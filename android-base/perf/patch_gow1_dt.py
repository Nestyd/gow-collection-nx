"""El parche de dt de God of War (patch_gow1_dt.py del autor del port) adaptado al C que genera el recompilador con
0001-vitarecomp.patch (macros ARC_V*): mismo remiendo, mismos 4 puntos. Falla si no encuentra alguno.
    python -I patch_gow1_dt.py <gen>/gow1"""
import glob, os, sys

MARK = '/* vitart: piso do dt */'
patches = [
    ('L_8110a274:; /* vstr s1, [r0] */\n    ARC_SW((r0 + 0x0u), ARC_VGSB(0, 1));\n', None,
     '    if (ARC_LW(0x812b75d0u)) ARC_VSS(0, 0, 0.0f); ' + MARK + '\n'),
    ('L_8110a2b6:; /* movt r0, #0x42c8 */\n    r0 = (r0 & 0xffffu) | 0x42c80000u;\n',
     'L_8110a2b6:; /* movt r0, #0x42c8 */\n    { uint32_t vt_floor = ARC_LW(0x812b75d0u); ' + MARK + '\n'
     '      r0 = vt_floor ? vt_floor : ((r0 & 0xffffu) | 0x42c80000u); }\n', ''),
    ('L_8110a282:; /* vmov s1, r5 */\n    ARC_VSSB(0, 1, r5);\n', None, '    ARC_SW(0x812b75d8u, 0u); ' + MARK + '\n'),
    ('L_8110a302:; /* vmov.f32 s0, s1 */\n    ARC_VSSB(0, 0, ARC_VGSB(0, 1));\n', None,
     '    ARC_SW(0x812b75d8u, 1u); ' + MARK + '\n'),
]
src = {p: open(p, encoding='utf-8').read() for p in sorted(glob.glob(os.path.join(sys.argv[1], 'arc_funcs_*.c')))}
if any(MARK in s for s in src.values()):
    sys.exit('patch_gow1_dt: ya estaba remendado')
touched = set()
for a, b, extra in patches:
    found = [p for p, s in src.items() for _ in range(s.count(a))]
    if len(found) != 1:
        sys.exit(f'patch_gow1_dt: "{a.splitlines()[0]}" aparece {len(found)} veces (se esperaba 1)')
    src[found[0]] = src[found[0]].replace(a, (b if b is not None else a) + extra)
    touched.add(found[0])
for p in sorted(touched):
    open(p, 'w', encoding='utf-8', newline='\n').write(src[p])
    print('patch_gow1_dt: remendado', os.path.basename(p))
