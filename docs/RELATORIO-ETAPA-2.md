# Relatório da segunda etapa (Toca 0.2.0)

Data: 13/12/2026. Base do TipOS: `TipGroup-inc/TipOS-staging`, commit
`c85b528` (origin/main), kernel OvsbK. Todos os testes abaixo rodaram no
TipOS de verdade, no QEMU, com a ISO `toca/experimental`.

## 1. Análise do que já existia

O que foi mantido sem mudanças:

- protocolo X11 próprio (`xp.c`), Pincel, gerenciador de janelas, painel,
  menu, notificações, Central de Configurações;
- otimizações da 0.1: upload de imagem em blocos, captura do fundo para a
  pseudo-transparência, alocador próprio (`aloca.c`), correções no kernel.

O que mudou de lugar ou foi ampliado:

- **Apps continuam dentro do processo do Toca.** No OvsbK não existe espaço
  de endereço por processo: cada programa precisa de um endereço fixo e o
  `fork` compartilha memória (a sonda confirma, seção 4). Um processo por
  app gastaria um slot de endereço e uma conexão X para cada um, sem
  isolamento de verdade. Dentro do Toca, todos dividem fontes, ícones e
  a conexão X.
- **Executar (Alt+F2) virou a Busca.** Não foi criado outro sistema: a
  mesma caixa agora também acha arquivos.
- **O menu ganhou uma aba "Aplicativos"** com as categorias, porque a lista
  passou de 7 para 18 itens.

## 2. Aplicativos novos

| App | O que faz | Limites reais |
|---|---|---|
| **Arquivos** | Barra de endereço, voltar/avançar/subir, lateral com locais, lista e ícones, copiar/recortar/colar, mover, renomear (F2), nova pasta e novo arquivo, propriedades, excluir com confirmação, menu de contexto, arrastar para outros apps | Só o `/tmp` grava |
| **Notas** | Notas em `/tmp/notas`, salvar e abrir `.txt`/`.md`, nota "fixada" na área de trabalho | Somem no boot |
| **Calculadora** | Básica, científica (sin, cos, log, raiz, potência, π) e programador (hex/bin/oct, AND/OR/XOR, deslocamentos), conversão de base | Precisão `double` |
| **Relógio** | Relógio, cronômetro com voltas, temporizador com notificação | Sem RTC: hora = tempo desde o boot |
| **Paint** | Lápis, pincel, borracha, balde, linha, retângulo, elipse, conta-gotas, paleta e RGB, desfazer/refazer (Ctrl+Z/Y), abrir e salvar PNG, copiar/colar imagem | PNG salvo precisa caber em 64 KB |
| **Imagens** | PNG, PPM/PGM/PBM e BMP; zoom (+, −, 0, 1), girar (r/R), anterior/próxima da pasta | PNG entrelaçado não é suportado |
| **Hex** | Offsets, hex e ASCII, edição por nibble, Tab troca de coluna, salvar com confirmação | Grava só no `/tmp` |
| **Archive** | Lista e extrai `.tar`, `.tar.gz`, `.tgz` e `.gz`; cria `.tar.gz` | Arquivo extraído de até 64 KB |
| **Logs** | Log do Toca, diagnóstico (roda a `toca-sonda`), arquivos `.log`, filtro, "só falhas", exportar | Log do kernel não é acessível (ver 4) |
| **Dispositivos** | CPU (cpuid), memória (sysinfo), vídeo, extensões X, entrada, drivers com nó em `/dev` | Só mostra o que consegue ler |
| **Manual** | Documentação offline do TipOS, do Toca e da Pincel, com busca | Texto embutido no binário |
| **Busca** | No Alt+F2: apps e arquivos (initramfs + `/tmp`) | Índice de 4000 itens |

Capturas reais em [`capturas/apps/`](capturas/apps/).

## 3. Infraestrutura compartilhada (Pincel)

- **`ui.c`:** kit de widgets em modo imediato. Inclui botões, campos,
  editor de texto, caixas, rádios, chaves, abas, deslizadores, listas,
  barras de rolagem, seletor de cores, menus de contexto e atalhos.
- **Diálogos modais:** mensagem, confirmação, texto e abrir/salvar com
  filtro de extensões.
- **Área de transferência** compartilhada entre os apps, para texto,
  arquivos e imagem.
- **Arrastar e soltar** entre janelas do Toca.
- **`fs.c`:** operações de arquivo com mensagens de erro em português e os
  limites do TipOS.
- **`assoc.c`:** associação de extensões. Duplo clique no Arquivos e Busca
  usam a mesma tabela.
- **`zip.c`:** DEFLATE, zlib e gzip, sem biblioteca externa. Conferido
  contra o zlib do Python nos dois sentidos.
- **`img.c`:** PNG (ler e gravar), PNM e BMP. Conferido contra o PIL.

Documentação da API: [`PINCEL.md`](PINCEL.md), também no Manual.

## 4. Investigação do TipOS

Medido pela `/bin/toca-sonda`, que roda em todo boot da ISO experimental e
também pelo app Logs. Saída completa no serial e em `/tmp/toca-sonda.log`.

| Área | Resultado | O que foi feito |
|---|---|---|
| Arquivos no `/tmp` | criar, ler, stat, link, unlink, mkdir: OK | — |
| `rename` e `rmdir` | **não existiam** | Implementados (`kernel/tmpfs-diretorios`) |
| Listar `/etc` e `/tmp` | **vinham vazios** | `getdents` corrigido (mesma branch) |
| `opendir` de subpasta do `/tmp` | **ENOTDIR** | Corrigido (mesma branch) |
| Limites do tmpfs | 64 KB por arquivo, 16 arquivos | Documentado; os apps avisam |
| Gravar fora do `/tmp` | `EROFS` | Documentado |
| `munmap` parcial | OK depois da correção da 0.1 | — |
| Vazamento de memória | 200 ciclos de `mmap`/`munmap` de 256 KB: livre igual antes e depois | Sem vazamento |
| FPU entre processos | OK depois da correção da 0.1 | — |
| Isolamento do `fork` | **FALHA**: o filho escreve na memória do pai | Limitação do projeto do OvsbK (espaço de endereço único). Não mexi: exige CR3 por processo, uma mudança grande para a Ohime decidir |
| `klogctl`, `/dev/kmsg`, `/proc` | Não existem (`ENOSYS`/`ENOENT`) | O app Logs explica em vez de inventar |
| Relógio | Sem RTC: `time()` começa em 0 | Relógio mostra tempo desde o boot |
| Áudio | Nenhum `/dev/dsp`, `/dev/snd` ou `/dev/audio` | Só documentado (abaixo) |
| `/lib` | Lista 0 entradas | Normal: binários estáticos |
| `/sys` da GPU | Valores fixos no kernel (não lidos do hardware) | Dispositivos não mostra esses valores |
| X11 | 0 erros de protocolo em todos os testes | — |
| Estabilidade | Teste de 23 passos com 9 apps abertos ao mesmo tempo: sem exceção de CPU, sem estouro de pilha | — |

**Achados da sessão do port do fvwm3** (não verificados pela sonda do
Toca, registrados para a Ohime):

1. No `fork`, os `rbp` salvos dentro da pilha copiada não são ajustados
   para o novo endereço. Código compilado com frame pointer faz o filho
   escrever na pilha do pai.
2. O `pipe2(O_CLOEXEC)` e o `F_SETFD` são ignorados. Por isso o
   `posix_spawn` do musl só retorna quando o filho termina.

O Toca não é afetado: o filho só faz syscalls cruas até o `execve`.

**Áudio:** precisaria de um driver no OvsbK (AC'97 ou Intel HDA no QEMU,
com `-device intel-hda`), de DMA com memória física contígua e de uma
interface como `/dev/dsp` (OSS). Hoje o kernel não tem nada disso, então
não há como tocar som a partir do Toca. Nenhum código foi escrito para
isso.

**Escalonador (MLFQ):** a mudança da 0.1 (envelhecimento em 20 ms) segue
valendo. Nenhum travamento apareceu nos testes desta etapa, então não
mexi mais nele.

### Branches para a Ohime revisar

Ficam em `~/tipos/tipos-main` (worktree do TipOS-staging). Cada uma sai de
`c85b528` e tem um patch em [`../integracao/por-branch/`](../integracao/por-branch/):

- `kernel/fpu-sse-por-processo`
- `kernel/mlfq-envelhecimento-20ms`
- `kernel/munmap-parcial`
- `kernel/socket-32k`
- `kernel/reboot`
- `kernel/tmpfs-diretorios` **(novo nesta etapa)**
- `fix/grub-comentarios`
- `toca/integracao` (Toca no initramfs, `tocastart`, tela de boot)
- `toca/experimental`: todas juntas mais a sonda no boot. É a ISO de teste.

## 5. Bugs encontrados e corrigidos nesta etapa

1. **Diálogo aberto por outro diálogo não aparecia.**
   - Exemplo: no Archive, "Extrair" → mensagem "não coube".
   - Causa: a janela só era redesenhada se nenhum diálogo sobrasse.
   - Correção: contador de geração dos diálogos em `ui.c`.
2. **Renomear perdia a primeira letra digitada.** O campo agora vem com o
   texto todo selecionado, e a primeira tecla substitui o texto.
3. **Notas: "Salvar como" no mesmo arquivo corrompia o caminho.** O
   `snprintf` copiava de um buffer para ele mesmo. Agora copia antes.
4. **`toca notifica` sobrescrevia o desktop em execução.** Como o `fork` é
   compartilhado, o comando agora é um binário separado, `toca-notifica`,
   e o lançador recusa `/bin/toca`.
5. **Kernel: `/etc` e `/tmp` listavam vazios; faltavam `rename` e `rmdir`;
   `opendir` em subpasta dava ENOTDIR.** Corrigidos na branch
   `kernel/tmpfs-diretorios`.

## 6. Testes

| Teste | Onde | Resultado |
|---|---|---|
| `make testes` | Host, 61 verificações: Pincel, protocolo, configuração, alocador, widgets, campos, DEFLATE/gzip | 61/61 OK |
| `tests/qemu_interacao.py` | TipOS/QEMU: menu, Monitor, Central, notificações, Sobre, desligar | OK (regressão) |
| `tests/qemu_apps.py` | TipOS/QEMU: Arquivos (criar, renomear, abrir no Notas), Notas (salvar), Calculadora (3 modos), Relógio | 14/14 OK |
| `tests/qemu_apps2.py` | TipOS/QEMU: ver abaixo | 23/23 OK |

O `tests/qemu_apps2.py` cobre:

- Paint: desenhar, desfazer, refazer e salvar PNG;
- Busca: achar o PNG e abrir no Imagens, que decodifica 400×300 e gira;
- Archive:
  - abrir `.pcf.gz` do initramfs;
  - avisar que não cabe no `/tmp`;
  - criar `.tar.gz` e extrair de volta;
  - reabrir o PNG extraído;
- Hex com `/etc/passwd`;
- Logs: rodar o diagnóstico;
- Dispositivos (4 abas) e Manual (busca);
- 9 apps abertos juntos, sem exceção e com 0 erros X.

Os cliques dos testes usam as coordenadas do log do Toca e são conferidos
pelo próprio log (`[toca] clique … em (x,y)`).

## 7. Tamanho e desempenho

| | 0.1.1 | 0.2.0 |
|---|---|---|
| Binário `toca` | 712 KB | 1,12 MB |
| `.bss` | 43 KB | 83 KB |
| Linhas de C em `src/` | 4.855 | 10.098 |

- **Memória:** a sonda mede 200 MB livres de 256 MB na arena do kernel
  antes do X subir. Os apps alocam o próprio estado só ao abrir e liberam
  ao fechar.
- **Envio para o X:** cada evento redesenha o app em memória, compara com o
  quadro anterior e manda só o retângulo que mudou. Digitar uma letra
  envia uma área pequena, não a janela inteira.
- **O que não foi medido:** tempo de quadro e uso de CPU por app. O OvsbK
  não tem `/proc` nem contadores por processo, e o relógio do QEMU sem KVM
  não é confiável para comparar milissegundos. Não há números inventados
  aqui.

## 8. Limitações conhecidas

- Tudo o que se grava some no próximo boot: o `/tmp` é a única área
  gravável, em RAM, com 16 arquivos de até 64 KB.
- Uma instância por app. Abrir de novo traz a janela existente.
- Programas externos (st, xclock): um de cada por vez, por causa do
  endereço fixo dos binários.
- Sem relógio real, áudio, rede, disco, USB ou log do kernel acessível.
- Imagens: PNG entrelaçado e BMP de 8 bits não abrem.
- Archive: zip não é suportado. Só tar e gzip.
- Arrastar e soltar funciona entre janelas do Toca, não com o st.

## 9. Para depois (não feito nesta etapa, como pedido)

Boot animado, temas, papel de parede Oxygen, miniaturas no Arquivos, visão
geral das janelas, animações avançadas e grupos de ícones.
