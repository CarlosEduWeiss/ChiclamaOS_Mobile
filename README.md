# ChiclamaOS Mobile 0.18 — Gradiente MT6261

Correção de espaço da v0.17, que excedeu o limite de 8 KiB no GCC ARM do usuário. Mantém o relógio, calendário e desenho de circuitos neon nas duas telas. Fundo, textos e decoração são renderizados em RGB565 no aparelho, sem imagens ou framebuffer adicional. Interface cyberpunk própria, com renderização no dispositivo. A versão anterior não precisa ser substituída.

## Compilar no Pop!_OS

Dependências: GCC ARM bare-metal, binutils ARM, make, compilador C nativo e libusb-1.0-0-dev (o ambiente da bancada já utilizava essas ferramentas).

```sh
cd ~/ChiclamaOS/mobile-v18
chmod +x build.sh run.sh test.sh
./build.sh
```

O build mantém o limite original de 8192 bytes de código e dados no bloco de RAM 0x70008000–0x70009fff. Retira diagnósticos sem uso, reduz buffers de LCD, compartilha as rotinas CRC e RAM e tenta os seguintes perfis, sempre mantendo os dois relógios, as telas e a navegação:

- Full: funcionalidades da v0.17.
- Compact: omite lcdinfo, blinfo e lidscan.
- Lean: além disso, reduz o buffer de teste de RAM de 512 para 128 bytes.
- Clock: além disso, desativa SHA256 no aparelho (menu e terminal informam que está indisponível). CRC32, RAM test, notas e menu permanecem.

Se houver erro não execute o dispositivo. Envie build-clock.log e build-clock.map (ou o log do perfil que falhou por um motivo diferente de image overflow). O script preserva o mapa de endereços por perfil para diagnosticar a ocupação real. run.sh exige a marca de compilação bem-sucedida.

## Brilho

O PWM interno conserva o período 649 e passa do limiar 520 para 620, aproximadamente 95% do período em vez de 80%. O valor da corrente dos ISINK permanece igual. O aumento de brilho depende da polaridade e do comportamento real do controlador; ainda não foi medido. A luz externa segue o GPIO1 ligado/desligado já conhecido — nenhum controle de intensidade externo foi validado.

Se o resultado ficar mais escuro, instável ou desconfortável, interrompa o teste. Para recompilar com o ajuste anterior, use:

```sh
CHICLAMA_PWM_THRESHOLD=520 ./build.sh
```

## Iniciar

Desconecte o telefone, desligue-o e execute:

```sh
./run.sh
```

Reconecte o telefone desligado quando aparecer Waiting for connection. O programa inicia a interface e conserva a conexão USB. Nenhuma gravação na flash é solicitada pelo programa. Preserve os backups originais. Para interromper, volte ao relógio e pressione a tecla de retorno, ou use Ctrl+C. Se necessário, desconecte e reinicie o aparelho para voltar ao software original.

## Controles

- Aberto: relógio na tela interna; OK abre menu; setas navegam; OK seleciona; retorno volta ao relógio.
- Fechado: relógio na tela externa; botão verde (KEY 52) alterna relógio, informações de sistema e teste CRC; botão vermelho (KEY 67) retorna ao relógio.
- A ordem dos botões externos e o sentido do sensor de tampa devem ser confirmados na bancada.
- O menu Cybersec contém diagnóstico, teste de RAM, CRC32 e SHA256.
- A primeira versão de notas é apenas uma nota volátil em RAM, editada pelo terminal.

Para usar o terminal:

```sh
./run.sh shell
```

No prompt chiclama>:

```text
note TESTE CHICLAMA
gui
```

Use gui internal ou gui external para testar um painel independentemente do sensor de tampa. A hora, a data (DD.MM.AAAA) e o dia da semana vêm do host por USB, não do RTC do telefone. A data e hora seguem o fuso configurado no Pop!_OS. Não misture host e payload de versões diferentes.

## Estado desta versão

A interface, o mapeamento de teclas e a integração dos caminhos gráficos existentes são experimentais e ainda precisam de teste no hardware. SMS, câmera, rádio, comunicação com outros dispositivos e microSD têm entradas de menu, mas nenhum driver operacional nesta versão. Não há envio de mensagens, captura de imagens, scanner RF, armazenamento persistente nem funcionamento autônomo sem USB. Não há acesso de escrita à flash pelo host desta versão.

Testes feitos no ambiente de desenvolvimento: lógica dos menus e teclas, posição e limites dos elementos do relógio em ambas as telas, codificação do calendário, mudança de dia, sintaxe C e testes lógicos dos quatro perfis, RAM scratch, vetores CRC32 e SHA256, e compilação do código compartilhado do host com backend serial. A compilação ARM final e o backend libusb precisam ser verificados no Pop!_OS do usuário. O endereço RAM e sequências de LCD foram preservados dos testes anteriores; o limite de memória continua protegido no linker. A integração de tela/iluminação não foi testada fisicamente.

Os antigos comandos de bancada para alternar GPIO50, luminosidade e menu do terminal foram retirados deste pacote; as versões anteriores continuam disponíveis no computador do usuário.
# ChiclamaOS_Mobile
# ChiclamaOS_Mobile
