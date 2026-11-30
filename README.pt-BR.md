# Meu Xbox

[English](README.md) | Português (Brasil)

Cliente não oficial de Xbox Remote Play para o homebrew do Nintendo Switch.

O Meu Xbox transmite o seu Xbox One ou Xbox Series para um Switch modificado. A interface foi feita para o controle, abre em português do Brasil e começa no login da Microsoft antes de mostrar os consoles da conta.

Este projeto é um fork do [LunarNX](https://github.com/thinkzhou/LunarNX), mantido como cliente só de Xbox. Código: [paulpolidoro/my-xbox-switch](https://github.com/paulpolidoro/my-xbox-switch).

> [!WARNING]
> O Meu Xbox é um homebrew em estágio inicial. Ele precisa de um Nintendo Switch modificado, capaz de rodar aplicativos NRO. Não funciona num console de varejo sem modificação.

## O que ele faz

- Login da Microsoft com QR code ou código de aparelho, digitado no celular ou no computador
- Sessão salva, para a próxima abertura ir direto à lista de consoles
- Lista dos consoles Xbox registrados na conta
- Conexão a um console ligado, ou despertar de um console em espera conectada
- Endereço IPv4 opcional do Xbox quando a rota automática não basta
- 720p, 1080p e 1440p, com taxa de bits de 5 a 30 Mbps
- Vídeo H.264, áudio e controle na sessão remota do Xbox
- Troca dos botões de face, mapeamento personalizado e vibração
- Botão Guide do Xbox pelo Home do Switch, por **L + R + Plus**, ou pelo menu da transmissão
- Menu durante o jogo com desempenho, configurações, mapeamento, retomada e desconexão
- Interface em português do Brasil, inglês, chinês simplificado e chinês tradicional

O Remote Play ainda depende das configurações do console, da conta Microsoft, do NAT e da rede. Uma conexão que funciona numa rede pode falhar em outra.

## Requisitos

- Um Nintendo Switch capaz de rodar homebrew, em geral com Atmosphere
- Homebrew Menu aberto com title override, para o app receber a memória completa
- Wi-Fi 5 GHz estável, ou conexão por cabo
- Um Xbox One ou Xbox Series com os recursos remotos ativados
- A conta Microsoft dona desse console

Abrir o app pelo Álbum entra no modo applet. Esse modo não tem memória suficiente para achar o console e transmitir. O app para numa tela que explica como abri-lo pelo Homebrew Menu.

## Instalação

A build já gera o pacote como `my-xbox.nro`. O título no menu é **Meu Xbox**. Numa instalação nova, o app cria a pasta `my-xbox` e grava nela o login, o `config.json` e o `lunarnx.log`.

1. Gere o NRO, ou copie uma build que você já tenha. A build no Docker grava o arquivo em `build/switch/my-xbox.nro`.
2. Coloque-o no cartão SD em:

   ```text
   sdmc:/switch/my-xbox/my-xbox.nro
   ```

3. No menu HOME do Switch, segure **R** e inicie qualquer jogo instalado. Continue segurando **R** até o Homebrew Menu aparecer.
4. Abra **Meu Xbox**.

Não compartilhe a pasta `sdmc:/switch/my-xbox/`. Ela pode conter o token da Microsoft, o `config.json`, identificadores do console e o `lunarnx.log`.

## Primeiros passos

1. Na tela de entrada, escolha **Entrar**.
2. Escaneie o QR code com um celular na mesma rede, ou abra o endereço mostrado e digite o código.
3. Depois que a Microsoft aceitar o login, a lista de consoles abre. Uma sessão salva pula essa etapa na próxima vez.
4. Escolha **Encontrar meu Xbox** se a lista estiver vazia.
5. Selecione um console pronto, ou um em espera que possa ser ligado.
6. Abra **Configurações** antes de conectar se quiser outra resolução, taxa de bits, layout de botões ou IP do Xbox.

Sair da conta volta para a tela de login da Microsoft. Vídeo e idioma valem como a tela de configurações indica: opções de transmissão na próxima conexão, idioma na próxima abertura do app.

## Configurações

| Configuração | Opções |
| --- | --- |
| Idioma | Sistema, português do Brasil, inglês, chinês simplificado, chinês tradicional |
| Resolução | 720p, 1080p, 1440p |
| Taxa de bits | 5, 10, 15, 20 ou 30 Mbps |
| Trocar A/B e X/Y | Desligado por padrão. Troca os dois pares durante o jogo |
| IP do Xbox | Vazio usa a rota normal. Um IPv4 válido é enviado como endereço preferido do console |

Comece em 720p quando a rede for incerta. 1080p e 1440p pedem um link mais limpo.

## Controles

Os botões de face seguem a posição física no controle, para o de baixo, o da direita, o da esquerda e o de cima baterem com o layout do Xbox.

| Nintendo Switch | Xbox |
| --- | --- |
| B (embaixo) | A |
| A (direita) | B |
| Y (esquerda) | X |
| X (em cima) | Y |
| L / R | LB / RB |
| ZL / ZR | LT / RT |
| Minus | View |
| Plus | Menu |
| Home, ou L + R + Plus | Guide do Xbox |
| Clique dos analógicos | L3 / R3 |
| Direcional e analógicos | Direcional e analógicos |

ZL e ZR são digitais no Switch, então cada gatilho sai totalmente solto ou totalmente pressionado.

A tela de mapeamento pode atribuir um botão ou uma combinação a cada função do Xbox. **Minus + Plus** continua reservado para desconectar. O botão Capture pode ser mapeado; o app só assume esse botão enquanto algum mapeamento o usa e devolve o comportamento de captura de tela quando a transmissão termina.

Durante a transmissão:

- Deslize da borda direita da tela para a esquerda para abrir o menu. Pressione **B** ou deslize de volta para fechar.
- O menu mostra desempenho, muda as configurações, edita o mapeamento, envia o botão Xbox, tenta retomar ou desconecta.
- Pressione **Minus + Plus juntos duas vezes em até três segundos** para parar. O menu também pede uma segunda confirmação antes de desconectar.

## Problemas comuns

- **O app não abre, ou mostra a tela de modo de abertura:** saia do app, segure **R** ao iniciar um jogo e abra o Meu Xbox pelo Homebrew Menu. Não abra pelo Álbum.
- **A imagem trava ou fica quadriculada:** use Wi-Fi 5 GHz, chegue mais perto do roteador, reduza outro tráfego, ou baixe para 720p e uma taxa de bits menor.
- **Nenhum Xbox aparece:** ligue o console, ative os recursos remotos e confirme que ele está na mesma conta Microsoft. Depois escolha **Encontrar meu Xbox**.
- **O console aparece como offline:** os recursos remotos estão desligados, ou o console não pode ser acordado nesse estado de energia.
- **A conexão falha:** confirme que o Xbox está ligado e acessível. Se a rota automática falhar, coloque o IPv4 do console nas configurações e tente de novo.
- **O código de login falha ou expira:** confira o Wi-Fi e comece o login de novo para gerar outro código.

## Build

A build do Switch usa Docker e devkitA64. O restante do fluxo para quem contribui está em [docs/development.md](docs/development.md).

```sh
docker run --rm --platform linux/amd64 -v "$PWD:/work" -w /work \
  devkitpro/devkita64:20251117 bash -lc '
    set -e
    export DEVKITPRO=/opt/devkitpro
    export PATH=/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
    make -f Makefile.switch -j$(nproc) \
      NETWORK_DIAG=0 CURL_PROVIDER=moonlight CURL_VERIFY=0 \
      CURL_VERBOSE=0 CURL_TIMEOUT_MS=30000
  '
```

O NRO fica em `build/switch/my-xbox.nro`. O alvo de compatibilidade é o hardware real do Switch.

## Créditos e licença

O Meu Xbox é mantido por [paulpolidoro](https://github.com/paulpolidoro) e parte do [LunarNX](https://github.com/thinkzhou/LunarNX), de thinkzhou. A pilha de transmissão também usa [libpeer](https://github.com/sepfy/libpeer), [Borealis](https://github.com/XITRIX/borealis), [FFmpeg](https://github.com/FFmpeg/FFmpeg), [libnx](https://github.com/switchbrew/libnx), [deko3d](https://github.com/devkitPro/deko3d) e [Moonlight-Switch](https://github.com/XITRIX/Moonlight-Switch). O comportamento do protocolo foi estudado com o [XStreaming](https://github.com/Geocld/XStreaming). A lista completa está em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

O código do cliente Xbox está disponível sob a licença MIT. O código de PlayStation continua na árvore em `src/ps/` e fica sob os termos AGPL-3.0 do chiaki-ng quando esse caminho é compilado e linkado. A build atual do Switch não linka esse caminho. Veja [LICENSE](LICENSE) e [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

O Meu Xbox não é afiliado, autorizado nem endossado pela Microsoft, Xbox, Nintendo ou pelos mantenedores dos projetos acima. Nomes de produtos e marcas pertencem aos seus donos.
