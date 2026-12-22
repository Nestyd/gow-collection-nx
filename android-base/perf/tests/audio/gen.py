"""Genera el programa de la prueba de audio: recorta de hle_ngs.cpp (ya parcheado) las funciones originales y sus
versiones rapidas y las une con los sustitutos de cabeza.h, voz.h y main.h. Aqui no hay copia del runtime ni del juego.
    python3 -I gen.py <hle_ngs.cpp> <salida.cpp>"""
import os, sys

here = os.path.dirname(os.path.abspath(__file__))
t = open(sys.argv[1], encoding='utf-8', newline='').read().replace('\r\n', '\n')
rd = lambda f: open(os.path.join(here, f), encoding='utf-8').read()


def cut(a, b):
    i = t.index(a)  # ValueError si el parche no esta aplicado
    return t[i:t.index(b, i)]


s=rd('cabeza.h')+cut('struct Reverb {','struct Voice {')+rd('voz.h')+cut('constexpr uint32_t kEnvelopeId','// >>> NGS_FAST_A')+cut('// >>> NGS_FAST_A','// <<< NGS_FAST_A')
s+=cut('bool render_source(','\n}\n')+'\n}\n'+cut('// >>> NGS_FAST_B','// <<< NGS_FAST_B')+cut('void run_reverb(Voice &b) {','// Compressor do bus')+cut('void run_compressor(Voice &b) {','// >>> NGS_FAST_C')
s+=cut('// >>> NGS_FAST_C','// <<< NGS_FAST_C')+cut('void mix_into(','} // namespace')+rd('main.h')
open(sys.argv[2], 'w', encoding='utf-8', newline='\n').write(s)
