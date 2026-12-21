"""Alterna cada SEG segundos entre 'clear' (reparto original del port) y la orden de prueba. Uso: python -I ab_test.py [ciclos] [seg] [orden]"""
import sys, time, os
cmdf = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cmd.txt')
ciclos = int(sys.argv[1]) if len(sys.argv) > 1 else 8
seg = int(sys.argv[2]) if len(sys.argv) > 2 else 15
orden = sys.argv[3] if len(sys.argv) > 3 else 'set Particle Thread=1,0x2B'
base = sys.argv[4] if len(sys.argv) > 4 else 'clear'
def send(c):
    with open(cmdf, 'a') as f: f.write(c + '\n')
    print(time.strftime('%H:%M:%S'), '->', c, flush=True)
send(base)
for i in range(ciclos):
    time.sleep(seg); send(orden)
    time.sleep(seg); send(base)
print('fin del A/B', flush=True)
