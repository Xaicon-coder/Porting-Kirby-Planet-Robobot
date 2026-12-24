# Licenze di terze parti

Questo elenco copre il codice e i dati di terze parti compilati in `PlanetPort.ipa`. È ricavato dal
log della build riuscita del 25 ottobre 2026 e dai sorgenti ai commit che quella build ha scaricato. I testi
completi sono in [`licenses/`](licenses/) e si leggono anche nell'app, in *Info > Licenze di terze
parti*, che usa [`licenses/components.json`](licenses/components.json).

Se cambi il commit di Azahar in `scripts/fetch_azahar.sh`, ricontrolla questo elenco,
`components.json` e i testi.

## Licenza dell'app compilata

- I sorgenti di PlanetPort sono sotto GPLv2 o successiva, come indicato all'inizio di ogni file.
- L'app compilata è distribuita sotto **GPLv3** ([LICENSE](LICENSE)), perché include file di Azahar
  sotto GPLv3 o successiva.
- Anche le parti sotto Apache 2.0, come MoltenVK, sono
  [compatibili con la GPLv3 ma non con la GPLv2](https://www.gnu.org/licenses/license-list.html#apache2).

Il codice sorgente dell'app è questo repository insieme ad Azahar al commit
`12bde376ce8fc2012af61ea791f94172a82e67e0` con i suoi sottomoduli. `scripts/fetch_azahar.sh` lo
scarica e `scripts/patch_azahar.py` applica le modifiche per iOS.

## Punto aperto: LibreSSL

Azahar collega LibreSSL 3.8.0, che contiene codice sotto le vecchie licenze OpenSSL e SSLeay. La
Free Software Foundation le considera
[incompatibili con la GPL](https://www.gnu.org/licenses/license-list.html#OpenSSL), e nel `LICENSE.txt`
di Azahar non c'è un'eccezione per OpenSSL. Il problema viene dal core e non si
risolve con una nota: serve un'eccezione degli autori di Azahar o una build senza LibreSSL.

## Componenti

| Componente | Versione o commit | Uso | Licenza | Testo |
|---|---|---|---|---|
| [Azahar e Citra](https://github.com/azahar-emu/azahar) | 12bde376 | Core di emulazione 3DS | GPL-3.0-or-later AND GPL-2.0-or-later | [LICENSE](LICENSE), [gpl-2.0.txt](licenses/gpl-2.0.txt) |
| [Anime4K](https://github.com/bloc97/Anime4K) | incluso in Azahar | Filtro per le texture | MIT | [anime4k.txt](licenses/anime4k.txt) |
| [Boost](https://github.com/azahar-emu/ext-boost) | 1.90 | Librerie C++ | BSL-1.0 | [boost.txt](licenses/boost.txt) |
| [cereal](https://github.com/USCiLab/cereal) | incluso in MoltenVK 1.4.1 | Serializzazione usata da MoltenVK | BSD-3-Clause | [cereal.txt](licenses/cereal.txt) |
| [CityHash](https://github.com/google/cityhash) | incluso in Azahar | Funzioni di hash | MIT | [cityhash.txt](licenses/cityhash.txt) |
| [cpp-httplib](https://github.com/yhirose/cpp-httplib) | 0.14.0 | Client HTTP | MIT | [cpp-httplib.txt](licenses/cpp-httplib.txt) |
| [Crypto++ (cryptopp-modern)](https://github.com/cryptopp-modern/cryptopp-modern) | 8d92d788 | Crittografia | BSL-1.0 e pubblico dominio | [cryptopp.txt](licenses/cryptopp.txt) |
| [dds-ktx](https://github.com/septag/dds-ktx) | c3ca8feb | Lettura di texture | BSD-2-Clause | [dds-ktx.txt](licenses/dds-ktx.txt) |
| [Dynarmic](https://github.com/azahar-emu/dynarmic) | a4660158 | Ricompilatore dinamico ARM (JIT) | 0BSD | [dynarmic.txt](licenses/dynarmic.txt) |
| [ENet](https://github.com/lsalzman/enet) | 1.3.18 | Rete per il multiplayer | MIT | [enet.txt](licenses/enet.txt) |
| [FAAD2](https://github.com/knik0/faad2) | 2.11.1 | Decodifica audio AAC | GPL-2.0-or-later | [faad2.txt](licenses/faad2.txt) |
| [fmt](https://github.com/fmtlib/fmt) | 12.0.0 | Formattazione del testo | MIT | [fmt.txt](licenses/fmt.txt) |
| [glslang](https://github.com/KhronosGroup/glslang) | 15.3.0 | Compilatore di shader | BSD-3-Clause, BSD-2-Clause, MIT, Apache-2.0 e GPL-3.0 con eccezione Bison | [glslang.txt](licenses/glslang.txt) |
| [GNU Unifont](https://unifoundry.com/unifont/) | 10.0.05 | Caratteri del font di sistema sostitutivo | GPL-2.0-or-later con GNU Font Embedding Exception | [gpl-2.0.txt](licenses/gpl-2.0.txt) |
| [LibreSSL](https://github.com/azahar-emu/ext-libressl-portable) | 3.8.0 | TLS e crittografia | OpenSSL, SSLeay e ISC | [libressl.txt](licenses/libressl.txt) |
| [LodePNG](https://github.com/lvandeve/lodepng) | 20241228 | Immagini PNG | Zlib | [lodepng.txt](licenses/lodepng.txt) |
| [mcl](https://github.com/azahar-emu/mcl) | 5fc4beaf | Libreria di supporto di Dynarmic | MIT | [mcl.txt](licenses/mcl.txt) |
| [MicroProfile](https://bitbucket.org/jonasmeyer/microprofile) | incluso in Azahar | Profilazione | Unlicense | [microprofile.txt](licenses/microprofile.txt) |
| [microtar](https://github.com/azahar-emu/microtar) | 5c8004c3 | Archivi tar | MIT | [microtar.txt](licenses/microtar.txt) |
| [MoltenVK](https://github.com/KhronosGroup/MoltenVK) | 1.4.1 | Vulkan su Metal | Apache-2.0 | [apache-2.0.txt](licenses/apache-2.0.txt) |
| [Montserrat](https://github.com/JulietaUla/Montserrat) | 4.000 | Caratteri del font di sistema sostitutivo | OFL-1.1 | [montserrat.txt](licenses/montserrat.txt) |
| [nihstro](https://github.com/neobrain/nihstro) | f4d8659d | Shader del 3DS | BSD-3-Clause | [nihstro.txt](licenses/nihstro.txt) |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.9.0 | Lettura di file JSON | MIT | [nlohmann-json.txt](licenses/nlohmann-json.txt) |
| [oaknut](https://github.com/merryhime/oaknut) | 6b1d57ea | Assembler ARM64 | MIT | [oaknut.txt](licenses/oaknut.txt) |
| [OpenAL Soft](https://github.com/azahar-emu/openal-soft) | 1.24.1 | Uscita audio e microfono | LGPL-2.0-or-later, BSD-3-Clause e licenza PFFFT | [openal-soft.txt](licenses/openal-soft.txt) |
| [robin-map](https://github.com/Tessil/robin-map) | 054ec5ad | Tabelle hash | MIT | [robin-map.txt](licenses/robin-map.txt) |
| [ScaleForce](https://github.com/BreadFish64/ScaleFish) | incluso in Azahar | Filtro per le texture | MIT | [scaleforce.txt](licenses/scaleforce.txt) |
| [sirit](https://github.com/azahar-emu/sirit) | 37d49d2a | Generatore SPIR-V | BSD-3-Clause | [sirit.txt](licenses/sirit.txt) |
| [SoundTouch](https://github.com/azahar-emu/soundtouch) | 2.3.3 | Elaborazione audio | LGPL-2.1-or-later | [soundtouch.txt](licenses/soundtouch.txt) |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | incluso in MoltenVK 1.4.1 | Traduzione degli shader in Metal | Apache-2.0 | [apache-2.0.txt](licenses/apache-2.0.txt) |
| [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) | aa6cef19 | Definizioni SPIR-V | MIT | [spirv-headers.txt](licenses/spirv-headers.txt) |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | incluso in MoltenVK 1.4.1 | Strumenti SPIR-V | Apache-2.0 | [apache-2.0.txt](licenses/apache-2.0.txt) |
| [Teakra](https://github.com/wwylele/teakra) | 3d697a18 | Emulazione del DSP | MIT | [teakra.txt](licenses/teakra.txt) |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | 409c16be | Definizioni Vulkan | Apache-2.0 o MIT | [apache-2.0.txt](licenses/apache-2.0.txt) |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | c788c521 | Gestione della memoria grafica | MIT | [vma.txt](licenses/vma.txt) |
| [xxHash](https://github.com/Cyan4973/xxHash) | 0.8.3 | Funzioni di hash | BSD-2-Clause | [xxhash.txt](licenses/xxhash.txt) |
| [Zstandard](https://github.com/facebook/zstd) | 1.5.7 | Compressione | BSD-3-Clause | [zstd.txt](licenses/zstd.txt) |

## Avvisi richiesti

- **Azahar e Citra**: Copyright Citra Emulator Project / Azahar Emulator Project
- **FAAD2**: Code from FAAD2 is copyright (c) Nero AG, www.nero.com
- **GNU Unifont**: Copyright (C) 1998-2017 Roman Czyborra, Paul Hardy, Qianqian Fang, Andrew Miller, et al.
- **LibreSSL**: This product includes software developed by the OpenSSL Project for use in the OpenSSL Toolkit (http://www.openssl.org/). This product includes cryptographic software written by Eric Young (eay@cryptsoft.com).
- **MoltenVK**: Copyright (c) 2015-2025 The Brenwill Workshop Ltd.
- **Montserrat**: Copyright 2011 - 2016 The Montserrat Project Authors (julieta.ulanovsky@gmail.com)
- **SoundTouch**: Copyright (c) Olli Parviainen
- **SPIRV-Cross**: Copyright 2015-2021 Arm Limited
- **SPIRV-Tools**: Copyright (c) 2015-2020 The Khronos Group Inc.
- **Vulkan-Headers**: Copyright 2015-2023 The Khronos Group Inc.

Azahar include anche dati sostitutivi degli archivi di sistema del 3DS, generati con
[citra_system_archives](https://github.com/B3n30/citra_system_archives) (GPLv2). Il font usa i
caratteri di Montserrat e GNU Unifont. I dati HRTF predefiniti di OpenAL Soft derivano dalle misure
[KEMAR](http://sound.media.mit.edu/resources/KEMAR.html) del MIT.
