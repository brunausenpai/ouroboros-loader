<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>Um launcher OLED de nova geração a 60 FPS para PlayStation 2 — com Caixas 3D 1:1 de PS2 e PS1 (Jewel Case), leitor nativo de manuais em PDF, Português (Brasil) integrado, 12 cores de destaque ao vivo e compatibilidade ampliada de controles USB.</strong>
</p>

<p align="center">
  <a href="README.md">🇺🇸 English</a> &nbsp;·&nbsp; <strong>🇧🇷 Português (Brasil)</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/vers%C3%A3o-1.1-E02A36?style=for-the-badge" alt="Versão 1.1" />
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

## Novidades da v1.1

### Novos Recursos e Melhorias Visuais
- **Caixa 3D 1:1 Original de PS1 (Jewel Case) & Capas Quadradas na Biblioteca:** Jogos de PS1 (POPS) agora exibem capas e miniaturas **1:1 quadradas** na tela inicial e abrem em uma **Jewel Case 3D 1:1 autêntica de PS1** — com laterais em acrílico transparente, lombada dupla visível pelo acrílico dos dois lados, barra esquerda cinza-fosca com relevo vertical `PLAYSTATION`, nervura cristalina vertical, tampa frontal acrílica com 4 travas internas, bandeja preta moldada e roseta central de 12 dentes.
- **Suporte Nativo a PS1 (POPS) via USB, HDD e SMB:** Aba dedicada `PS1` com detecção automática de Game ID dos arquivos `.VCD` + cache `pops_ids.cfg` inclusive na rede SMB, e proteção contra tela preta caso o `POPSTARTER.ELF` não esteja no Memory Card ou USB.
- **Português (Brasil) Integrado no ELF:** Tradução completa em `Português (Brasil)` embutida diretamente no executável (sem precisar de arquivo `.lng` externo), selecionável em `Configurações de Tela → Idioma`.
- **Sistema de Favoritos, Filtro (`L2`) e Selo `ÚLTIMO JOGADO`:** Marque favoritos com `L3` (fixados no topo automaticamente), filtre para **Somente Favoritos** com `L2` (pílula dourada `★ FAV` no topo), salte letras com `L1/R1`, busque jogos pelo nome com `R3` e veja o selo `ÚLTIMO JOGADO` no último título aberto.
- **Diagnóstico Passo-a-Passo do SMB & Reconexão Rápida:** Pílulas ao vivo `SMB` / `SMB OFF` e `USB PAD` na barra superior, opção **Reconectar SMB** no menu Rede (e `SELECT` na aba SMB vazia) e painel visual de 5 etapas (`Cabo > IP/DHCP > SMB > Login > Pasta`) com motivos traduzidos.
- **VMC Automático (8 MB) em 1 Clique & Contador de Cheats `.cht`:** Crie e associe um VMC de 8 MB no Slot 1 com 1 clique no menu do jogo, e veja quantos cheats ativos e linhas de código existem em `CHT/{GAME_ID}.cht`.
- **Detecção Automática de `bgm.ogg` & Marcadores Persistentes de PDF:** Basta colocar `bgm.ogg` no USB/MC/SMB para tocar música ambiente automaticamente, e os manuais PDF agora lembram a última página lida entre reinícios (`pdf_bookmarks.cfg`).

### Performance no PS2 Real e Correções
- **Correção Completa da Conexão e Listagem de Jogos via SMB no PS2:** Corrigida a espera de IP DHCP, desconexão limpa (`CLOSESHARE` + `LOGOFF`) antes de reconectar, varredura nativa de diretórios SMB via `fileXioDopen`/`fileXioDread` com separador `\` e fechamento do diretório antes de montar cada ISO, além de atualização imediata após conectar ou apertar `SELECT`.
- **Carregamento de Mídias Muito Mais Rápido & 60 FPS Travados:** Thread de I/O em prioridade inferior à UI (`33 < 31`) eliminando quedas de FPS ao navegar; downscale IDCT por hardware para `_BG.jpg` e `_COV.jpg` grandes (**4× mais rápido e 4× menos RAM/VRAM**); decodificação PNG *zero-copy*; cascata estrita de prioridade (`Capa → Fundo → Logo → Miniaturas`); fundo escurecido em passe único opaco e cache de estado `GS_ATEST`.
- **Correção de Travamento e Erro nos Manuais PDF:** Removido o pré-carregamento bloqueante na thread principal, restaurado buffer único limpo de `512 KB` CT16 com dithering Bayer 2×2 e abertura rápida em blocos de 64 KB.
- **Correção dos Fundos (`_BG`) na Caixa 3D e Qualidade Visual:** Os fundos agora atualizam ao vivo ao trocar de jogo (`↑/↓`) dentro da tela 3D, falta temporária de RAM não desativa mais fundos permanentemente, filtro bilinear 2×2 elimina serrilhado nas artes 3D e o reflexo diagonal sobre a capa foi removido para manter a arte 100% nítida.
- **Correções de Menus e Memória:** Restaurada a abertura do seletor de **Cor da Interface** e da **Configuração de Rede** (conflito de IDs corrigido) e corrigido vazamento de memória/arquivo no `bgmLoad()`.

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
├── POPS/                  # Jogos de PS1 (.VCD) e POPSTARTER.ELF (para SMB, mantenha o ELF em mc0:/POPS/ ou mass0:/POPS/)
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
| **Biblioteca** | `D-Pad / Analógico Esq.` Navegar · `×` Abrir Caixa 3D · `□` Informações · `△` Opções do Jogo · `L1 / R1` Salto A–Z · `L2` Só Favoritos · `L3` Favoritar · `R3` Buscar · `START` Menu · `SELECT` Atualizar / Reconectar SMB |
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
  make ULTIMATE2C=1 LOCALVERSION=Ouroboros-1.1 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

O executável gerado (`OPNPS2LD.ELF`) pode ser copiado diretamente para o Memory Card, pendrive USB ou testado no PCSX2.

---

## Créditos e Agradecimentos

O Ouroboros Loader foi construído com base e inspiração em projetos open-source incríveis da comunidade:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Base do loader para PlayStation 2, drivers BDM/USB/SMB/HDD, PADEMU, VMC, GSM e toda a arquitetura EE/IOP.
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
