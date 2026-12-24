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
| xxHash | `engine/third_party/xxhash` | BSD-2-Clause, testo nel file |

SDL3, FreeType, HarfBuzz, Fontconfig, curl, OpenSSL, shaderc, il loader Vulkan, libvpx, Opus e miniupnpc si installano a parte. Un pacchetto
che li contiene deve includere anche le loro licenze.

## Logo

La scritta usa il carattere [Outfit](https://github.com/Outfitio/Outfit-Fonts), SIL Open Font License.
