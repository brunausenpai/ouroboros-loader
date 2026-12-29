<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>Um launcher OLED de nova geração a 60 FPS para PlayStation 2 — com Caixas 3D 1:1 de PS2 e PS1 (Jewel Case), suporte nativo ao PS1 Ember e POPS, leitor de manuais PDF, calibração CRT interativa, atualizador MC1 embutido, Português (Brasil) integrado, 12 cores de destaque ao vivo e compatibilidade ampliada de controles USB.</strong>
</p>

<p align="center">
  <a href="README.md">🇺🇸 English</a> &nbsp;·&nbsp; <strong>🇧🇷 Português (Brasil)</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/vers%C3%A3o-1.2-E02A36?style=for-the-badge" alt="Versão 1.2" />
  <img src="https://img.shields.io/badge/plataforma-PlayStation%202-003791?style=for-the-badge" alt="PlayStation 2" />
  <img src="https://img.shields.io/badge/desempenho-60%20FPS-107C10?style=for-the-badge" alt="60 FPS" />
  <img src="https://img.shields.io/badge/licen%C3%A7a-AFL--3.0-555555?style=for-the-badge" alt="Licença AFL-3.0" />
</p>

<p align="center">
  <img src="docs/preview-pt.gif" alt="Demonstração Ouroboros Loader (Português)" width="820" />
</p>

---

> [!IMPORTANT]
> **Para ter a experiência completa de mídias, artes, metadados e manuais em PDF, utilize o [Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)!**
>
> O Ouroboros Loader utiliza capas em alta nitidez (`_COV`, `_COV2`, `_LAB`), fundos Hero em tela cheia (`_BG`), Clear Logos (`_LGO`), arte de disco (`_ICO`), screenshots de gameplay (`_SCR`, `_SCR2`), arquivos `.cfg` de informações e manuais em PDF otimizados para o hardware do PS2 (`_MANUAL.pdf`). O **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** baixa, formata e converte automaticamente todas as mídias e manuais diretamente para o seu pendrive/HD/rede SMB do PS2.

---

## Novidades da v1.2

### Integração Nativa ao PS1 Ember (USB / HDD / MX4SIO / SMB)
- **Abrir Jogos PS1 no Ember Direto da Aba PS1:** Varredura automática de `EMBER/games/<PastaDoJogo>` (`.cue`/`.bin`) em USB/BDM, HDD e SMB lado a lado com jogos POPS `.VCD`, com detecção e cache automático de Game ID (`ember_ids.cfg`) para exibir capas 1:1 quadradas, metadados, manuais PDF e a **Caixa Jewel Case 3D 1:1 de PS1**. *(Coloque o `ember.elf` oficial sem modificações + `LICENSE.txt` de [Gageformer/Ember](https://github.com/Gageformer/Ember) e sua própria BIOS `bios.bin` em `EMBER/`.)*
- **Controles Nativos + USB/BT Funcionando no Ember (USB e SMB):** Inicialização IOP limpa (`LoadELFFromFileWithPartitionNoReset` + `smsutils` + `usbd` + `usb_pademu`/`bt_pademu`) e correção completa do hook `rom0:SIO2MAN` entrada `#25`, fazendo **controles nativos de PS2 e controles USB (XInput, Xbox, 8BitDo, PS4, PS5)** funcionarem juntos no Ember além de **Memory Cards físicos de PS2/PS1** (`memory card: ps2` / `ps1`).
- **Menu de Configurações do Ember direto no PS2 (Global e por Jogo):** Edite todas as 11 opções do `settings.txt` pelo controle em **Menu → Sistema → `Configurações do Ember (PS1)`** (com preset 1-clique **`Padrão CRT 240p + MC PS2`** no botão `△`) ou crie ajustes individuais por jogo apertando `△` sobre qualquer título PS1 do Ember.
- **Seletor Multi-Disco (`Discs.txt`) & Gerenciador de Cheats (`Cheats.txt`):** Jogos multi-disco de PS1 abrem um seletor elegante (`Disco 1 / 2 / 3...`) antes de iniciar, e cheats em `Cheats.txt` podem ser ligados/desligados (`*`) diretamente pelo controle.

### Atualizador Embutido, Calibração CRT & Melhorias na Biblioteca
- **Atualizador `mc0:/BOOT/BOOT.ELF` Integrado (SMB e USB):** Atualize o Ouroboros no Memory Card 1 direto em **Menu → Sistema → `Atualizar BOOT.ELF (MC1)`** — procura primeiro na pasta **SMB** do PC (sem precisar tirar o pendrive do PS2!) e depois no USB, valida o `\x7FELF` inteiro na RAM, grava com barra de progresso, faz verificação byte a byte e reinicia direto na versão nova.
- **Calibração Interativa de Tela CRT (Posição X / Y / Overscan):** Em **Menu → Interface**, aperte `□` (`Ajustar CRT`) para enquadrar as 4 bordas ao vivo na sua TV de tubo (`D-Pad` X/Y, `L1/R1` Overscan, `△` Resetar, Confirmar para salvar).
- **Estatísticas de Partidas & Ordenação Rápida (`L2`):** Registra quantas vezes cada jogo foi iniciado (`play_stats.cfg`, com selo `Jogado Nx` na tela Info) e permite alternar com `L2` entre **`Todos (A–Z)` → `Mais Jogados (TOP)` → `Somente Favoritos (FAV)`**.
- **Protetor Anti-Burn-in para CRT/OLED & Barra de Diagnóstico do Sistema:** Escurecimento suave automático após 3 minutos parado protegendo TVs CRT e OLED, mais barra de diagnóstico na aba **Sistema** com **espaço livre real no MC1** e status do **Ember**.

### Otimizações de SMB, PDF, APPS & Hardware Real
- **SMB com Suporte a `.ZSO` + `.ISO`, Cache Persistente e Keepalive:** Leitura direta via `fileXioOpen` + descompressão LZ4 para `.ZSO` e `.ISO` na rede, cache de lista `games.bin` via `fileXio` com fallback automático para `mc0:/OPL/smb_dvd.bin` em shares somente leitura (limpo ao apertar `SELECT`), e keepalive `SMB_DEVCTL_ECHO` a cada 25s com reconexão silenciosa eliminando desconexões ociosas.
- **Correção de Manuais PDF & Artes 3D via SMB:** Substituído o `fopen()` em `keepcase_pdf.c` e `keepcase_box3d.c` por `fileXio` / leitura em blocos de 32 KB e corrigidos os caminhos `smb0:\ART\`, garantindo contracapas (`_COV2`), lombadas (`_LAB`), discos (`_ICO`) e manuais PDF suaves também via rede SMB.
- **Decodificação de Artes Ainda Mais Rápida & Correção de APPS USB:** Adicionada redução 2× em streaming para `_COV.png`/`_BG.png` grandes e escala otimizada para `_COV.jpg` (`<= 256×360`), além da correção do travamento ao abrir APPS/POPS pelo USB.

---

<details>
<summary><strong>Destaques da Versão Anterior (v1.1)</strong></summary>

- **Caixa 3D 1:1 Original de PS1 (Jewel Case) & Capas Quadradas**
- **Suporte Nativo a PS1 POPS (USB / HDD / SMB)**
- **Português (Brasil) Embutido no ELF**
- **Favoritos (`L3`), Salto A–Z (`L1/R1`), Busca (`R3`) e Selo `ÚLTIMO JOGADO`**
- **Diagnóstico Passo-a-Passo do SMB, VMC Automático 8 MB em 1 Clique, Contador `.cht`, `bgm.ogg` Automático e Marcadores Persistentes de PDF**

</details>

---

## Principais Recursos

- **Interface OLED a 60 FPS:** Fundos Hero em tela cheia, Clear Logos centralizadas, painéis com bordas 100% arredondadas e navegação fluida entre USB (BDM / exFAT e FAT32), SMB, HDD, PS1 (POPS) e APPS.
- **Caixa PS2 Keep-Case 3D 1:1 & Caixa PS1 Jewel Case 3D 1:1:**
  - Animação suave saindo da prateleira diretamente sobre a biblioteca.
  - Rotação 360° pelos analógicos, giro rápido 90° em `L1/R1`, zoom `L2/R2` e troca de jogos (`↑/↓`) sem sair do modo 3D.
  - Interiores moldados autênticos (`256×256` PS2 Amaray e bandeja PS1 com roseta de 12 dentes), lombada procedural quando faltar `_LAB` e animação de ejeção/inserção do disco.
- **Leitor Nativo de Manual PDF no PS2:** Leia manuais multi-página (`ART/{GAME_ID}_MANUAL.pdf`) direto no PlayStation 2 com virada de página (`L1/R1`, `↑/↓` ±5 págs), zoom (`L2/R2`), movimentação pelo D-Pad/analógico e marcador salvo automaticamente.
- **Tela de Informações do Jogo (`□ Info`):** Ficha técnica completa, selos ativos de `VMC`/`GSM`/`CHT`, descrição ajustada ao card e duas capturas de tela (`_SCR` / `_SCR2`) com ampliação em tela cheia (`□`).
- **12 Cores de Destaque ao Vivo:** Personalize toda a cor da interface em tempo real (`Start → Interface → Cor da interface`).
- **Compatibilidade Ampliada de Controles USB (Menu e Jogos via PADEMU):**
  - Suporte Plug & Play para **controles USB XInput** (Microsoft Xbox 360 / One / Series, 8BitDo Ultimate / 2C / Pro 2 / SN30 Pro / Arcade Leverless, GameSir, Flydigi, Machenike G5 Pro, Logitech F310/F710, PowerA, PDP, Hori, Razer, EasySMX, GuliKit, Redragon).
  - Suporte nativo via USB para **controles PlayStation**: **PS5 DualSense**, **PS5 DualSense Edge**, **DualShock 4 (v1/v2 e Adaptador Sem Fio Oficial)** e **DualShock 3**.
  - Aba dedicada **Jogadores** para configurar P1/P2 facilmente entre controles USB e portas nativas do PS2.
- **Interface Bilíngue Integrada:** **Português (Brasil)** e **Inglês** nativos embutidos diretamente no ELF.

---

## Galeria

| Biblioteca Hero (60 FPS) | Ficha Técnica & Screenshots |
| :---: | :---: |
| ![Biblioteca Hero](docs/assets/preview-library.png) | ![Ficha Técnica](docs/assets/preview-info.png) |

| Caixa PS2 3D 1:1 | Interior Moldado Amaray & Disco 3D |
| :---: | :---: |
| ![Caixa PS2 3D](docs/assets/preview-box3d.png) | ![Interior e Disco](docs/assets/preview-interior.png) |

| Leitor Nativo de Manual PDF | Animação de Inserção de Disco |
| :---: | :---: |
| ![Leitor de Manual PDF](docs/assets/preview-pdf.png) | ![Inserção de Disco](docs/assets/preview-launch.png) |

| Cores de Destaque ao Vivo | Aba Jogadores USB |
| :---: | :---: |
| ![Cores de Destaque ao Vivo](docs/assets/preview-colors.png) | ![Aba Jogadores USB](docs/assets/preview-players.png) |

---

## Estrutura de Pastas e Mídias

> [!TIP]
> Você não precisa preparar esses arquivos manualmente — o **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** baixa, redimensiona e converte os manuais PDF para o formato compatível com o PS2 automaticamente!

```text
<Raiz do USB (exFAT/FAT32) / SMB / HDD>/
├── DVD/                   # Jogos de PS2 em DVD (.iso / .zso)
├── CD/                    # Jogos de PS2 em CD (.iso / .zso)
├── EMBER/                 # Emulador nativo PS1 Ember (ember.elf, LICENSE.txt, bios.bin, settings.txt, games/<Jogo>/)
├── POPS/                  # Jogos clássicos PS1 POPS (.VCD) e POPSTARTER.ELF
├── APPS/                  # Aplicativos homebrew (.ELF)
├── VMC/                   # Memory Cards Virtuais (.bin)
├── CHT/                   # Arquivos de cheats PS2RD ({GAME_ID}.cht)
├── CFG/                   # Metadados {GAME_ID}.cfg (Título, Gênero, Ano, Desenvolvedora, Descrição)
└── ART/
    ├── {GAME_ID}_COV.png/.jpg   # Capa Frontal (retangular PS2, quadrada 1:1 PS1)
    ├── {GAME_ID}_COV2.png/.jpg  # Contracapa (Caixa 3D)
    ├── {GAME_ID}_LAB.png/.jpg   # Lombada (Caixa 3D)
    ├── {GAME_ID}_BG.jpg/.png    # Fundo Hero em Tela Cheia
    ├── {GAME_ID}_LGO.png        # Clear Logo
    ├── {GAME_ID}_ICO.png        # Arte do Disco DVD/CD
    ├── {GAME_ID}_SCR.png/.jpg   # Screenshot 1
    ├── {GAME_ID}_SCR2.png/.jpg  # Screenshot 2
    └── {GAME_ID}_MANUAL.pdf     # Manual PDF compatível com PS2 (DCTDecode / FlateDecode)
```

---

## Controles

| Tela | Comandos |
| :--- | :--- |
| **Biblioteca** | `D-Pad / Analógico Esq.` Navegar · `×` Abrir Caixa 3D · `□` Informações · `△` Opções do Jogo (incl. Ember e Cheats) · `L1 / R1` Salto A–Z · `L2` Ordenar (`A–Z / Mais Jogados / Favoritos`) · `L3` Favoritar · `R3` Buscar · `START` Menu · `SELECT` Atualizar / Reconectar SMB |
| **Caixa 3D** | `Analógico Esq. / Dir.` Girar 360° · `L1 / R1` Girar 90° · `L2 / R2` Zoom · `D-Pad Esq./Dir.` Escolher Ação · `D-Pad Cima/Baixo` Trocar Jogo · `×` Confirmar · `□` Giro Automático · `△` Resetar Ângulo · `○` Voltar |
| **Manual PDF** | `L1 / R1` Página Anterior / Próxima · `D-Pad Cima/Baixo` ±5 Páginas · `L2 / R2` Zoom · `D-Pad / Analógico` Mover com zoom · `△` Capa · `□` Resetar 100% · `○` Fechar |
| **Informações** | `□` Ampliar Screenshot · `△` Favoritar · `↑ / ↓` Trocar Jogo · `×` Iniciar · `○` Voltar |
| **Aba Jogadores** | `×` Alternar P1/P2 · `□` Inverter P1 ↔ P2 · `△` Automático · `○` Salvar e Voltar |

---

## Compilação a partir do Código-Fonte

O Ouroboros Loader compila diretamente usando o container oficial `ps2dev/ps2dev`:

```bash
docker run --rm -v "$(pwd):/work" -w /work ps2dev/ps2dev:latest sh -c '
  set -e
  export PATH=$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PATH
  apk add --no-cache make bash
  make ULTIMATE2C=1 PADEMU=1 LOCALVERSION=Ouroboros-1.2 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

O executável gerado (`OPNPS2LD.ELF`) pode ser copiado diretamente para o Memory Card, pendrive USB ou testado no PCSX2.

---

## Créditos e Agradecimentos

O Ouroboros Loader foi construído com base e inspiração em projetos open-source incríveis da comunidade:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Base do loader para PlayStation 2, drivers BDM/USB/SMB/HDD, PADEMU, VMC, GSM e toda a arquitetura EE/IOP.
- **[Ember](https://github.com/Gageformer/Ember)** (`Gageformer`) — Emulador nativo de PlayStation 1 para PlayStation 2 integrado como backend de primeira classe (não incluso; baixe o `ember.elf` oficial + `LICENSE.txt` separadamente).
- **[PS2SDK](https://github.com/ps2dev/ps2sdk) & [gsKit](https://github.com/ps2dev/gsKit)** (`ps2dev`) — Toolchain de desenvolvimento EE/IOP, pilha USB e biblioteca gráfica para o Graphics Synthesizer do PS2.
- **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** (`brunausenpai`) — Aplicativo complementar oficial para gerenciar dispositivos PS2, baixar artes/metadados e converter manuais PDF para o Ouroboros Loader.
- **Bibliotecas de Terceiros:** `libpng`, `libjpeg`, `zlib`, `libvorbis` e `FreeType` para decodificação nativa de imagens, áudio e manuais PDF no console.
- **Referências de Mídia da Comunidade:** LaunchBox Games Database e VideoGameManual.

---

## Aviso de Transparência

> [!NOTE]
> **Desenvolvimento Assistido por IA:** Inteligência Artificial (IA) foi utilizada como ferramenta de apoio durante a criação, otimização e documentação do Ouroboros Loader.

---

## Licença

Distribuído sob a **Academic Free License version 3.0 (AFL-3.0)**, seguindo a licença original do Open PS2 Loader. Consulte o arquivo [LICENSE](LICENSE) para mais detalhes.
