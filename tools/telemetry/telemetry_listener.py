"""Receptor de telemetria + canal de ordenes hacia la Switch.
Uso: python -I telemetry_listener.py [puerto] [salida.ndjson] [archivo_ordenes]
Escucha TCP, muestra una linea por segundo y guarda todo en .ndjson. Cada linea que se anada al archivo de ordenes
(por defecto cmd.txt junto al script) se envia a la Switch (p.ej. 'set Particle Thread=1,0x2B' o 'clear')."""
import base64, json, socket, sys, time, os, threading
port = int(sys.argv[1]) if len(sys.argv) > 1 else 28771
out = sys.argv[2] if len(sys.argv) > 2 else time.strftime('telemetria_%Y%m%d_%H%M%S.ndjson')
cmdf = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cmd.txt')
open(cmdf, 'a').close()
conn = [None]
def watch():
    pos = os.path.getsize(cmdf)
    while True:
        time.sleep(0.2)
        try: sz = os.path.getsize(cmdf)
        except OSError: continue
        if sz < pos: pos = 0
        if sz > pos:
            with open(cmdf, 'rb') as f: f.seek(pos); data = f.read(); pos = sz
            c = conn[0]
            if c:
                try: c.sendall(data); print('>>> orden enviada:', data.decode().strip().replace('\n', ' | '), flush=True)
                except Exception as e: print('no se pudo enviar', e, flush=True)
            else: print('(sin conexion; orden descartada)', flush=True)
threading.Thread(target=watch, daemon=True).start()
lock = threading.Lock(); fh = open(out, 'a', encoding='utf-8')
def atiende(c, a):
    # Un hilo por conexion: si la Switch se cierra sin avisar, la vieja caduca y no bloquea a la nueva.
    c.settimeout(20); buf = b''
    try:
        while True:
            d = c.recv(65536)
            if not d: break
            buf += d
            while b'\n' in buf:
                ln, buf = buf.split(b'\n', 1)
                try: j = json.loads(ln)
                except Exception: continue
                if 'img' in j: # captura de una marca o de un bajon de FPS
                    n = os.path.basename(j['img']); d = os.path.join(os.path.dirname(out), 'capturas'); os.makedirs(d, exist_ok=True)
                    if n.endswith('.jpg'):
                        with open(os.path.join(d, n), 'wb') as im: im.write(base64.b64decode(j['b64']))
                        print('CAPTURA', n, flush=True)
                    continue
                with lock:
                    if 'log' in j:
                        with open(out + '.log', 'a', encoding='utf-8') as lf: lf.write(j['log'] + '\n')
                        continue
                    fh.write(json.dumps(j) + '\n'); fh.flush()
                th = sorted(j.get('th', {}).items(), key=lambda kv: -kv[1][4])[:4]
                ths = ' '.join(f"{k.split('#')[0]}={v[4]*100:.0f}%" for k, v in th)
                print(f"{j['seq']:4d} [{j.get('tune','?')[:22]:22s}] fps={j['fps']:5.1f} ft={j['ft_avg']:5.1f}/{j['ft_max']:6.1f}ms cpu={j.get('cpu','-')} | {ths}", flush=True)
    except Exception as e: print('error', a, e, flush=True)
    if conn[0] is c: conn[0] = None
    c.close(); print('desconectado', a, flush=True)
srv = socket.socket(); srv.bind(('0.0.0.0', port)); srv.listen(8)
print(f'escuchando en :{port} -> {out} | ordenes en {cmdf}', flush=True)
while True:
    c, a = srv.accept(); conn[0] = c; print('conectado', a, flush=True)
    threading.Thread(target=atiende, args=(c, a), daemon=True).start()
