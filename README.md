# Terminal OEE

Firmware do terminal industrial de operacao e apontamento OEE.

## Hardware

- ESP32 DevKit (PlatformIO: `esp32dev`)
- Display circular GC9A01 240x240
- Quatro sensores touch TTP223

## Pinagem

| Funcao | GPIO |
|---|---:|
| Display SCK | 18 |
| Display MOSI | 23 |
| Display CS | 21 |
| Display DC | 27 |
| Display RST | 4 |
| Touch Cima | 32 |
| Touch Baixo | 33 |
| Touch Confirmar | 25 |
| Touch Voltar | 26 |

Sensores TTP223 alimentados em 3,3 V, GND comum e saida digital no GPIO indicado.

## Wi-Fi

A configuracao de rede e feita pela interface do terminal. O firmware procura redes, permite selecionar um SSID e digitar a senha pelo teclado de caracteres. As credenciais sao armazenadas na memoria NVS usando Preferences e reutilizadas na inicializacao.

No teclado:
- Cima/Baixo: percorrem os caracteres.
- Confirmar (toque curto): adiciona o caractere.
- Voltar: apaga o ultimo caractere; com campo vazio, retorna a lista.
- Confirmar (pressionado por aproximadamente 1,6 s): inicia a conexao.

## Preparar a senha OTA

1. Copie `include/secrets.example.h` para `include/secrets.h`.
2. Edite `include/secrets.h` e substitua o texto de exemplo por uma senha OTA forte.
3. **Nao versione nem compartilhe `include/secrets.h`.** O arquivo ja esta no `.gitignore`.

Sem esse arquivo local, o firmware compila, mas o servico OTA fica desabilitado.

## Compilacao e gravacao USB

Use o ambiente padrao:

```powershell
pio run -e esp32dev
pio run -e esp32dev -t upload
```

## Atualizacao OTA

Depois de gravar inicialmente por USB, configurar o Wi-Fi e preparar `include/secrets.h`, conecte o computador a mesma rede do terminal.

No PowerShell, defina a mesma senha configurada em `secrets.h`:

```powershell
$env:PIO_OTA_PASSWORD = "SUA_SENHA_OTA"
pio run -e esp32dev_ota -t upload
```

O ambiente OTA usa o hostname mDNS `terminal-oee.local`. Se a resolucao mDNS nao funcionar na rede, substitua temporariamente `upload_port` em `platformio.ini` pelo endereco IP exibido na tela apos conectar ao Wi-Fi.

O OTA requer que o ESP32 esteja ligado, conectado a mesma rede e executando um firmware com OTA habilitado. Mantenha o acesso USB disponivel como recuperacao caso a rede ou a atualizacao falhe.

## Estado do desenvolvimento

Firmware v0.4.0: navegacao com quatro sensores, configuracao Wi-Fi e suporte OTA. A integracao com o portal OEE ainda nao foi ativada; OP e justificativas continuam sendo demonstrativas.
