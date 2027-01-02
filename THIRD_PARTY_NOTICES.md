# Crediti e licenze

PlanetPort è distribuito con la licenza [EUPL-1.2](LICENSE).

## Il motore

La cartella `engine/` è un'opera derivata, modificata da PlanetPort dal **24 dicembre 2026**:

| Opera | Autore | Versione di partenza | Licenza |
|---|---|---|---|
| [3dsrecomp](https://github.com/nathsou/3dsrecomp) | Nathan Soufflet (nathsou) e collaboratori | `1649de2175fb5a83994917f8a9d78e44d27edbd9` | EUPL-1.2 |
| [3dsrecomp, ramo per Windows](https://github.com/tsapZ/3dsrecomp) | tsapZ | `5178d72138f464511bae002575019e4382cd5c69` | EUPL-1.2 |

Modifiche fatte all'importazione: rimossi il supporto ai portali Skylanders e i file degli altri giochi, compreso
l'elenco delle pipeline grafiche registrato giocando; menu e impostazioni presi dalla versione di nathsou;
corretta la compilazione di `runtime/setup.cpp` su Linux. Le modifiche successive sono nella cronologia di git.

Gli autori di 3dsrecomp non hanno approvato PlanetPort e non ne sono responsabili.

## Librerie nel repository

| Libreria | Cartella | Licenza |
|---|---|---|
| Vulkan Memory Allocator | `engine/third_party/vma` | MIT, testo nel file |
| [CityHash](https://github.com/google/cityhash) di Google, riscritto in un solo file | `engine/third_party/cityhash` | MIT, testo nella cartella |
| xxHash | `engine/third_party/xxhash` | BSD-2-Clause, testo nel file |
| [Recomp Achievements](https://github.com/elripalda/RecompAchievements) di Ripalda | `engine/third_party/recomp_achievements` | Recomp Achievements License 1.0, che per i giochi con una licenza approvata da OSI permette di usare la loro |
| [cJSON](https://github.com/DaveGamble/cJSON) di Dave Gamble | `engine/third_party/recomp_achievements/cjson` | MIT |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) di RetroAchievements.org | `engine/third_party/recomp_achievements/rcheevos` | MIT |
| Pesi di RealESRGAN x4plus-anime e realesr-animevideov3, di [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) di Xintao Wang | `engine/third_party/realesrgan` | BSD-3-Clause, testo nella cartella |

SDL3, FreeType, HarfBuzz, Fontconfig, curl, OpenSSL, shaderc, il loader Vulkan, libvpx, Opus e miniupnpc si installano a parte. Un pacchetto
che li contiene deve includere anche le loro licenze.

## Nel pacchetto per Windows

Il pacchetto creato da `planetport/pacchetto.py` contiene anche, con le licenze in `licenses/`:

| Che cosa | A che cosa serve | Licenza |
|---|---|---|
| clang, lld e compiler-rt ([LLVM](https://llvm.org), da MSYS2) | compilano il gioco sul computer di chi gioca | Apache-2.0 con eccezione LLVM |
| [Python](https://www.python.org) | esegue il traduttore | PSF-2.0 |
| [citra_system_archives](https://github.com/B3n30/citra_system_archives) di B3n30 | sostituti liberi degli archivi di sistema del 3DS | GPL-2.0 |

## Nelle app per telefono

Le licenze sono nell'app, nella cartella `licenze/`. Nessuna delle due contiene il gioco.

| Che cosa | App | Licenza |
|---|---|---|
| [SDL3](https://libsdl.org) | Android e iPhone | zlib |
| [FreeType](https://freetype.org) | Android | FreeType License |
| [HarfBuzz](https://harfbuzz.github.io) | Android | Old MIT |
| [shaderc](https://github.com/google/shaderc), con glslang e SPIRV-Tools | Android | Apache-2.0, BSD e MIT |

## Logo e launcher

I testi del launcher usano il carattere [M PLUS 1p](https://github.com/coz-m/MPLUS_FONTS), SIL Open Font License
(`planetport/launcher/arte/OFL.txt`); la scritta del logo usa [Outfit](https://github.com/Outfitio/Outfit-Fonts), con la
stessa licenza. I disegni del launcher sono originali di PlanetPort e li traccia
[nanosvg](https://github.com/memononen/nanosvg), licenza zlib (`engine/third_party/nanosvg/`).
