# Il motore di PlanetPort

Traduce il codice ARM11 di un programma per Nintendo 3DS in C, che si compila per il dispositivo su cui gira. Le
funzioni della console (sistema, grafica PICA200, audio, comandi) sono riscritte per i sistemi moderni.

È derivato da [3dsrecomp](https://github.com/nathsou/3dsrecomp) di nathsou e dal
[ramo per Windows](https://github.com/tsapZ/3dsrecomp) di tsapZ, modificati da PlanetPort dal 24 dicembre 2026.
Licenza EUPL-1.2 ([testo](LICENSE), [crediti](../THIRD_PARTY_NOTICES.md)).

| Cartella | Contenuto |
|---|---|
| `tools/recomp/` | il traduttore da ARM e Thumb a C (Python) |
| `tools/extract.py` | lettura del dump |
| `tools/port.py` | estrazione, traduzione e compilazione in un comando |
| `runtime/` | kernel, servizi, grafica, audio, comandi, menu |
| `games/0004000000183600/` | indirizzi di funzioni trovati provando Robobot, per ora vuoto |
| `tests/` | prove di regressione, che richiedono il dump ([istruzioni](tests/README.md)) |

## Compilare

Serve il tuo dump. Tutto ciò che ne deriva (`data/`, `generated/`, `build-*/`) resta sul tuo computer: non
pubblicarlo.

**Windows**, nella finestra MSYS2 CLANG64:

```sh
pacman -S --needed mingw-w64-clang-x86_64-{clang,lld,cmake,ninja,python,sdl3,freetype,harfbuzz,fontconfig,curl,openssl,shaderc,vulkan-headers,vulkan-loader,pkgconf,dlfcn,libvpx,opus,miniupnpc}
```

**Mac con Apple Silicon:** `brew install cmake ninja sdl3`, più gli strumenti da riga di comando di Xcode.

**Linux:** clang, cmake, ninja, SDL 3.4 o successiva, header Vulkan 1.4, shaderc, FreeType, HarfBuzz, Fontconfig,
curl e OpenSSL; per il [gioco a distanza](../docs/MULTIPLAYER.md) anche libvpx, Opus e miniupnpc. Per Ubuntu 24.04 i comandi esatti sono nel [workflow](../.github/workflows/motore.yml).

Robobot si chiude all'avvio se manca l'archivio di sistema dei Mii. I sostituti liberi del progetto
[Azahar](https://github.com/azahar-emu/azahar), che non sono file del gioco, si importano una volta sola:

```sh
git clone --depth 1 https://github.com/azahar-emu/azahar ../../azahar
python3 tools/import_system_archives.py ../../azahar
```

Poi, da questa cartella:

```sh
python3 tools/port.py "/percorso/del/tuo/dump.3ds" kirbypr
./build-kirbypr/kirbypr data/kirbypr
```

Un dump cifrato richiede anche le chiavi della tua console: le opzioni sono all'inizio di `tools/extract.py`.
