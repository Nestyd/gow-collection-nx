"""Prepara la app del juego: acepta un .zip o una carpeta; extrae y localiza la raíz (la que tiene gow1.self).

    python3 -I unpack_game.py <zip|carpeta> <carpeta temporal>     -> imprime la raíz
"""
import os
import sys
import zipfile


def root_of(d):
    for base, dirs, files in os.walk(d):
        if "gow1.self" in files:
            return base
    sys.exit("error: no se encuentra gow1.self (¿es la app PCSA00126?)")


def main():
    src, tmp = sys.argv[1], sys.argv[2]
    if os.path.isdir(src):
        print(root_of(src))
        return
    with zipfile.ZipFile(src) as z:
        z.extractall(tmp)  # extractall ya descarta rutas absolutas y ".."
    print(root_of(tmp))


main()
