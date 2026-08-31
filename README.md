# NoteMySample

Plugin VST3 (e AU/Standalone) de análise que mostra **a nota, o acorde, a tonalidade e a escala**
de qualquer material de áudio que passe por ele. Coloque depois do sampler, toque o sample, leia.

> **Download:** um único `NoteMySample.vst3` que funciona no macOS, Windows e Linux —
> veja a [última release](https://github.com/andrebeltrame/NoteMySample/releases/latest).

Feito para o problema real de quem trabalha com música eletrônica: pads e atmos vêm de sample packs
com o nome da nota errada, ou afinados fora do A=440, e isso só aparece quando já está batendo com o
resto da faixa.

![Interface do NoteMySample](docs/preview.png)

## O que ele mostra

Tudo em um painel só. Não há página de configurações nem janela secundária.

| Leitura | O que é |
| --- | --- |
| **Note** | A nota principal com o desvio em **cents** e a frequência medida. Se o material todo estiver fora do diapasão, aparece também a referência real (`ref A=432.0 Hz`). |
| **Chord** | O acorde atual, com baixo invertido quando houver (`Fmaj7/A`), e uma barra de confiança. |
| **Notes** | Todas as notas simultâneas detectadas, com oitava na numeração do Ableton (dó central = C3). |
| **Key / Scale** | Tonalidade e escala/modo, com os graus da escala abaixo. |
| **Pitch classes** | As doze classes de altura: barra sólida é a janela atual, o fundo mais claro é a média de todo o take. |
| **Progression** | A progressão como ela passou. Com o transporte rodando, cada célula é **um compasso**, numerado. |

Dois botões: **Hold** congela a leitura, **Reset** esquece a tonalidade e a progressão e recomeça.

## Uso no Ableton

1. Coloque o NoteMySample **depois** do sampler (ou em qualquer ponto da cadeia — o áudio passa intacto).
2. Toque o sample. Uma nota longa resolve em menos de meio segundo.
3. Para uma faixa inteira, deixe rodar alguns compassos: a tonalidade e a progressão se acumulam.

Para saber a nota de um one-shot, basta tocá-lo — sem transporte, a progressão é recortada a cada
mudança de acorde em vez de por compasso.

O plugin **não altera o áudio** e não introduz latência.

## Escalas e acordes reconhecidos

- **Acordes:** maior, menor, dim, aug, sus2, sus4, 5 (power chord), 6, m6, 7, maj7, m7, mMaj7, m7b5,
  dim7, add9, maj9, m9, 9 — em qualquer inversão, com detecção de baixo.
- **Escalas:** maior, menor natural, dórico, frígio, lídio, mixolídio, lócrio, menor harmônica,
  menor melódica e frígio dominante.

## Como funciona

O processamento fica todo em `Source/Analysis/`, que é C++ puro sem dependência de JUCE — dá para
compilar e testar a DSP sozinha.

1. **Espectro.** FFT de 8192 pontos com janela de Hann, comprimido em escala log acima de um piso de
   ruído estimado pela mediana do espectro. Picos com interpolação parabólica dão precisão
   sub-bin — é daí que sai a leitura em cents.
2. **Soma harmônica.** Cada candidato de MIDI 21 a 108 pontua pela energia dos seus 8 primeiros
   harmônicos. Depois vem uma subtração iterativa que remove o padrão harmônico de cada nota
   encontrada, junto com supressão de fantasmas de sub-oitava.
3. **Chroma.** Construído a partir das notas que sobreviveram à subtração, e não do espectro cru.
   Essa é a diferença que importa: o 7º parcial de qualquer nota cai a menos de um terço de semitom
   da sua sétima menor, e o 5º parcial cai na terça maior. Chroma cru transforma um pad de F# menor
   em F#m7 e um power chord em sus4. Chroma por notas, não.
4. **Afinação.** YIN no domínio do tempo refina o fundamental em material quase monofônico
   (precisão de poucos cents). O desvio global do A=440 sai da média circular dos picos, ponderada
   pela magnitude, com integração lenta — é uma propriedade do sample, não do frame.
5. **Acorde.** Casamento com templates de graus ponderados (fundamental e terça pesam mais que a
   nona), viés a favor de tríades, e histerese para a leitura não piscar.
6. **Tonalidade.** Correlação de perfis Krumhansl-Schmuckler para maior/menor, mais perfis modais,
   sobre o chroma acumulado do take inteiro.

A análise roda numa **thread de baixa prioridade**; o `processBlock` só faz o downmix para mono e
empurra num FIFO lock-free. Uma FFT de 8192 pontos mais uma passada de YIN a cada hop é muito mais
trabalho do que um callback de áudio pode pagar.

### Nota sobre a leitura principal

Em material polifônico, a nota grande **segue a fundamental do acorde**, não o parcial mais forte.
Numa pad de Emaj7 o G# costuma soar mais alto que o E, e responder "G#" para "que nota é essa pad?"
é exatamente o erro que este plugin existe para evitar.

## Compilando

Requer CMake 3.22+ e um compilador C++17. O JUCE 8.0.4 é baixado automaticamente.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

O VST3 sai em `build/NoteMySample_artefacts/Release/VST3/`.

Se você já tem um clone do JUCE, aponte para ele e evite o download:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DNMS_JUCE_PATH=/caminho/para/JUCE
```

No Linux são necessários os headers de desenvolvimento:

```bash
sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev \
                 libxcomposite-dev libasound2-dev libfreetype-dev libfontconfig1-dev
```

### Instalando

| Sistema | Destino |
| --- | --- |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` (e `.../Components/` para o AU) |
| Windows | `C:\Program Files\Common Files\VST3\` |
| Linux | `~/.vst3/` |

No macOS o bundle é assinado ad-hoc, mas não é notarizado, então na primeira vez use botão direito
→ Abrir ou rode `xattr -dr com.apple.quarantine NoteMySample.vst3`.

## Um bundle, todas as plataformas

Um `.vst3` é uma **pasta**, não um arquivo, e o formato guarda o binário de cada plataforma em uma
subpasta própria de `Contents/`:

```
NoteMySample.vst3/Contents/
├── MacOS/NoteMySample             macOS, universal Intel + Apple Silicon
├── x86_64-win/NoteMySample.vst3   Windows
├── x86_64-linux/NoteMySample.so   Linux
├── Info.plist, PkgInfo            metadados do bundle macOS, ignorados no resto
└── Resources/moduleinfo.json
```

Nada impede que um bundle carregue todos: o host só olha a pasta da plataforma onde está rodando.
É por isso que a release traz **um** `NoteMySample.vst3` para copiar em qualquer máquina, em vez de
um download por sistema. O CI monta isso com `Tools/merge_vst3_bundle.sh`, que também roda local:

```bash
Tools/merge_vst3_bundle.sh saida/NoteMySample.vst3 mac/NoteMySample.vst3 win/NoteMySample.vst3
```

No Windows, o bundle em pasta é o formato padrão desde o VST3 SDK 3.6.10. Ableton Live 10.1+ e os
hosts modernos leem normalmente; hosts muito antigos que só aceitam um `.dll` avulso, não.

O Audio Unit continua sendo um download separado — o AU é um formato à parte e não cabe dentro de um
bundle VST3.

## Testes

A camada de análise é exercitada com sinais sintéticos — notas isoladas de A0 a D#3, material
desafinado, dez acordes, três progressões, e o comportamento em silêncio:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target nms_analysis_tests
./build/nms_analysis_tests
```

Para ver a interface sem abrir uma DAW, o renderizador offline gera um PNG da tela:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DNMS_BUILD_PREVIEW=ON
cmake --build build --target nms_preview
./build/nms_preview_artefacts/Release/nms_preview docs/preview.png
```

## Limitações conhecidas

- Material percussivo sem altura definida (kicks, noise, risers) não tem nota — a leitura fica
  instável de propósito em vez de inventar uma resposta.
- Em samples muito curtos (menos de ~200 ms) a tonalidade não tem material suficiente; a barra de
  confiança mostra isso.
- Modos que compartilham o mesmo conjunto de notas (dórico, eólio, jônio…) são ambíguos por
  natureza. O detector usa o peso da tônica para escolher, e a confiança cai quando o segundo lugar
  está perto — um empate entre relativa maior e menor aparece como tal.
- A janela de 8192 amostras (~186 ms a 44.1 kHz) limita a velocidade em progressões muito rápidas.

## Licença

O código deste repositório está sob a licença MIT (veja `LICENSE`). O JUCE tem licenciamento
próprio: uso pessoal e projetos open source sob GPLv3 são gratuitos, e há licenças comerciais para
distribuição de código fechado — confira em <https://juce.com/get-juce>.
