<p align="center">
  <img src="docs/assets/ouroboros-logo.png" alt="Ouroboros Loader" width="140" />
</p>

<h1 align="center">OUROBOROS LOADER</h1>

<p align="center">
  <strong>Um launcher OLED de nova geração a 60 FPS para PlayStation 2 — com Caixas PS2 3D 1:1, leitor nativo de manuais em PDF, 12 cores de destaque ao vivo e compatibilidade ampliada de controles USB.</strong>
</p>

<p align="center">
  <a href="README.md">🇺🇸 English</a> &nbsp;·&nbsp; <strong>🇧🇷 Português (Brasil)</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/vers%C3%A3o-1.0-E02A36?style=for-the-badge" alt="Versão 1.0" />
  <img src="https://img.shields.io/badge/plataforma-PlayStation%202-003791?style=for-the-badge" alt="PlayStation 2" />
  <img src="https://img.shields.io/badge/desempenho-60%20FPS-107C10?style=for-the-badge" alt="60 FPS" />
  <img src="https://img.shields.io/badge/licen%C3%A7a-AFL--3.0-555555?style=for-the-badge" alt="Licença AFL-3.0" />
</p>

<p align="center">
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_PT.mp4">
    <img src="docs/preview-pt.gif" alt="Vídeo Demonstração Ouroboros Loader 1.0 (Português)" width="820" />
  </a><br />
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_PT.mp4"><strong>▶ Assistir Vídeo Completo em 1080p com Áudio (Português · MP4)</strong></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/brunausenpai/ouroboros-loader/releases/download/v1.0.0/Ouroboros_1.0_Showcase_EN.mp4">🇺🇸 English (MP4)</a>
</p>

---

> [!IMPORTANT]
> **Para ter a experiência completa de mídias, artes, metadados e manuais em PDF, utilize o [Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)!**
>
> O Ouroboros Loader utiliza capas em alta nitidez (`_COV`, `_COV2`, `_LAB`), fundos Hero em tela cheia (`_BG`), Clear Logos (`_LGO`), arte de disco (`_ICO`), screenshots de gameplay (`_SCR`, `_SCR2`), arquivos `.cfg` de informações e manuais em PDF otimizados para o hardware do PS2 (`_MANUAL.pdf`). O **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** baixa, formata e converte automaticamente todas as mídias e manuais diretamente para o seu pendrive/HD/rede SMB do PS2.

---

## Principais Recursos

- **Interface OLED a 60 FPS:** Fundos Hero em tela cheia, Clear Logos centralizadas, painéis com bordas 100% arredondadas e navegação fluida entre USB (BDM), SMB, HDD e APPS.
- **Caixa PS2 Amaray Preta 3D 1:1:**
  - Animação suave saindo da prateleira diretamente sobre a biblioteca.
  - Rotação 360° pelos analógicos e zoom `L2/R2` para inspecionar frente, lombada e verso.
  - Interior moldado 1:1 em `256×256` (porta Memory Card, clipes do manual e trava do disco).
  - Ejeção interativa do disco e animação integrada de inserção de disco com card de carregamento Ouroboros.
- **Leitor Nativo de Manual PDF no PS2:** Leia manuais multi-página (`ART/{GAME_ID}_MANUAL.pdf`) direto no PlayStation 2 com virada de página (`L1/R1`), zoom (`L2/R2`) e movimentação pelo D-Pad.
- **Tela de Informações do Jogo (`□ Info`):** Ficha técnica completa, descrição ajustada ao card e duas capturas de tela reais (`_SCR` / `_SCR2`).
- **12 Cores de Destaque ao Vivo:** Personalize toda a cor da interface em tempo real (`Start → Interface → Cor da interface`).
- **Compatibilidade Ampliada de Controles USB (Menu e Jogos via PADEMU):**
  - Suporte Plug & Play para **controles USB XInput** (Microsoft Xbox 360 e clones, 8BitDo Ultimate 2C / Arcade Leverless / Pro, GameSir, Flydigi, Machenike G5 Pro, Logitech F310/F710, PowerA, PDP, Hori, Razer, EasySMX, Gulikit).
  - Suporte nativo via USB para **controles PlayStation**: **PS5 DualSense**, **PS5 DualSense Edge**, **DualShock 4 (v1/v2 e Adaptador Sem Fio Oficial)** e **DualShock 3**.
  - Aba dedicada **Jogadores** para configurar P1/P2 facilmente entre controles USB e portas nativas do PS2.
- **Interface Bilíngue Automática:** Alterna automaticamente entre **Português (Brasil)** e **Inglês** conforme o idioma configurado no OPL.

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
<Raiz do USB / SMB / HDD>/
├── DVD/                   # Jogos de PS2 em DVD (.iso / .zso)
├── CD/                    # Jogos de PS2 em CD (.iso / .zso)
├── APPS/                  # Aplicativos homebrew (.ELF)
├── CFG/                   # Metadados {GAME_ID}.cfg (Título, Gênero, Ano, Desenvolvedora, Descrição)
└── ART/
    ├── {GAME_ID}_COV.png      # Capa Frontal
    ├── {GAME_ID}_COV2.png     # Contracapa (Caixa 3D)
    ├── {GAME_ID}_LAB.png      # Lombada (Caixa 3D)
    ├── {GAME_ID}_BG.png       # Fundo Hero em Tela Cheia
    ├── {GAME_ID}_LGO.png      # Clear Logo
    ├── {GAME_ID}_ICO.png      # Arte do Disco DVD
    ├── {GAME_ID}_SCR.png      # Screenshot 1
    ├── {GAME_ID}_SCR2.png     # Screenshot 2
    └── {GAME_ID}_MANUAL.pdf   # Manual PDF compatível com PS2 (DCTDecode / FlateDecode)
```

---

## Controles

| Tela | Comandos |
| :--- | :--- |
| **Biblioteca** | `D-Pad / Analógico Esq.` Navegar · `×` Abrir Caixa 3D · `□` Informações · `△` Opções do Jogo · `START` Menu Principal · `SELECT` Atualizar |
| **Caixa 3D** | `Analógico Esq. / Dir.` Girar 360° · `L2 / R2` Zoom · `D-Pad Esq./Dir.` Escolher Ação · `×` Confirmar · `□` Giro Automático · `△` Resetar Ângulo · `○` Voltar |
| **Manual PDF** | `L1 / R1` Página Anterior / Próxima · `L2 / R2` Zoom · `D-Pad` Mover página com zoom · `□` Resetar 100% · `○` Fechar |
| **Aba Jogadores** | `×` Alternar P1/P2 · `□` Inverter P1 ↔ P2 · `△` Automático · `○` Salvar e Voltar |

---

## Compilação a partir do Código-Fonte

O Ouroboros Loader compila diretamente usando o container oficial `ps2dev/ps2dev`:

```bash
docker run --rm -v "$(pwd):/work" -w /work ps2dev/ps2dev:latest sh -c '
  set -e
  export PATH=$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PATH
  apk add --no-cache make bash
  make ULTIMATE2C=1 LOCALVERSION=Ouroboros-1.0 EE_OBJS_DIR=obj.ultimate2c/ EE_ASM_DIR=asm.ultimate2c/ OPNPS2LD.ELF
'
```

O executável gerado (`OPNPS2LD.ELF`) pode ser copiado diretamente para o Memory Card, pendrive USB ou testado no PCSX2.

---

## Créditos e Agradecimentos

O Ouroboros Loader foi construído com base e inspiração em projetos open-source incríveis da comunidade:

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** (`ps2homebrew`) — Base do loader para PlayStation 2, drivers BDM/USB/SMB/HDD, PADEMU, VMC, GSM e toda a arquitetura EE/IOP.
- **[PS2SDK](https://github.com/ps2dev/ps2sdk) & [gsKit](https://github.com/ps2dev/gsKit)** (`ps2dev`) — Toolchain de desenvolvimento EE/IOP, pilha USB e biblioteca gráfica para o Graphics Synthesizer do PS2.
- **[Ouroboros Manager](https://github.com/brunausenpai/ouroboros-manager)** (`brunausenpai`) — Aplicativo complementar oficial para gerenciar dispositivos PS2, baixar artes/metadados e converter manuais PDF para o Ouroboros Loader.
- **Bibliotecas de Terceiros:** `libpng`, `libjpeg`, `zlib` e `FreeType` para decodificação nativa de imagens e manuais PDF no console.
- **Referências de Mídia da Comunidade:** LaunchBox Games Database e VideoGameManual.

> [!NOTE]
> **Desenvolvimento Assistido por IA:** Inteligência Artificial (IA) foi utilizada como ferramenta de apoio na criação, desenvolvimento, documentação e testes deste projeto.

---

## Aviso de Transparência

> [!NOTE]
> **Desenvolvimento Assistido por IA:** Inteligência Artificial (IA) foi utilizada como ferramenta de apoio durante a criação, otimização e documentação do Ouroboros Loader.

---

## Licença

Distribuído sob a **Academic Free License version 3.0 (AFL-3.0)**, seguindo a licença original do Open PS2 Loader. Consulte o arquivo [LICENSE](LICENSE) para mais detalhes.
