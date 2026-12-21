// Descifra la capa PFS de una app de Vita con la licencia (work.bin) del usuario.
// OJO: la biblioteca imprime material de la licencia: redirigir la salida y borrarla.
#include <cstdint>
#include <functional>
#include <memory>
#include <fstream>
#include <iostream>
#include <string>
#include "PsvPfsParserConfig.h"
#include "rif2zrif.h"

int main(int argc, char **argv) {
    if (argc < 4) { std::cerr << "uso: pfsdec work.bin <origen> <destino>\n"; return 2; }
    std::ifstream f(argv[1], std::ios::binary | std::ios::ate);
    if (!f) { std::cerr << "no se abre work.bin\n"; return 2; }
    std::string z = rif2zrif(f);
    std::string src = argv[2], dst = argv[3], arg;
    return execute(z, src, dst, F00DEncryptorTypes::native, arg, nullptr) < 0 ? 1 : 0;
}
