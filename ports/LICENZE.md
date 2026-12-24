# Licenze delle build Android e Windows

PlanetPort per Android e per Windows è Azahar (commit `12bde376ce8fc2012af61ea791f94172a82e67e0`)
con le modifiche di `scripts/patch_azahar_ports.py`. I programmi compilati sono distribuiti sotto
GPLv3. Il codice sorgente corrispondente è il repository
https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot insieme ad Azahar a quel commit con i
suoi sottomoduli, che `scripts/fetch_azahar.sh` scarica.

I componenti del core sono gli stessi dell'app per iPhone, elencati in `THIRD_PARTY_NOTICES.md`
nel repository, tranne MoltenVK, cereal e SPIRV-Cross, che servono solo su iOS. LibreSSL non è
incluso. In più ci sono questi:

| Componente | Build | Licenza | Testo |
|---|---|---|---|
| cubeb | entrambe | ISC | cubeb.txt |
| inih | entrambe | BSD-3-Clause | inih.txt |
| Xbyak | entrambe (x86_64) | BSD-3-Clause | xbyak.txt |
| Zydis e Zycore | entrambe (x86_64) | MIT | zydis.txt, zycore.txt |
| SPIRV-Tools | entrambe | Apache-2.0 | spirv-tools.txt |
| glad e intestazioni Khronos | entrambe | MIT, pubblico dominio e Apache-2.0 | apache-2.0.txt |
| libadrenotools | Android | BSD-2-Clause | libadrenotools.txt |
| linkernsbypass | Android | BSD-2-Clause | linkernsbypass.txt |
| libyuv | Android | BSD-3-Clause | libyuv.txt |
| Vulkan Validation Layers | Android | Apache-2.0 | apache-2.0.txt |
| AndroidX, Material Components, Kotlin, Coil, OkHttp, Okio, ini4j | Android | Apache-2.0 | apache-2.0.txt |
| java-string-similarity | Android | MIT, Copyright 2015 Thibault Debatty | https://github.com/tdebatty/java-string-similarity |
| Qt 6.10.3 | Windows | usato sotto GPLv3 | LICENSE.txt |
| SDL 2 | Windows | Zlib | sdl2.txt |
| QDarkStyleSheet | Windows | MIT e CC BY 4.0 | qdarkstyle.txt, qdarkstyle-midnight-blue.txt |

I sorgenti di Qt 6.10.3 sono su https://download.qt.io/archive/qt/6.10/6.10.3/.
