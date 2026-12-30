# Placa de controle do Gira, v0.1

Rascunho para revisão, de 24/12/2026. Ainda não foi fabricada nem testada. Abra `kicad/gira-placa.kicad_pro` no KiCad 7 ou mais novo.

## O que a placa faz
Recebe 12 V da placa USB-C PD (depois da chave), gera 5 V e liga a ESP32-C3 SuperMini, o driver TMC2209, o motor, o sensor MT6701 e o servo. Tem duas camadas, 1,6 mm de espessura, 43,8 mm de largura e 60,9 mm de comprimento, com a aba da SuperMini.

## Diferenças em relação ao esquema antigo
| Item | Esquema antigo | Placa |
|---|---|---|
| 12 V no driver | VCC_IO (lógica) | VM (motor) |
| Lógica do driver | sem 3,3 V | VIO em 3,3 V |
| 5VOUT do driver | ligado aos 5 V | não usado |
| UART | GPIO 20 e 21 | GPIO 5 (RX) e 4 (TX), como no firmware |
| Resistor da UART | 4k7 | 1k |
| Capacitor de 5 V | 1000 uF | 220 uF, limite do R-78E5.0-1.0 |
| Entrada do motor | sem capacitor | 100 uF + 100 nF |
| Proteções | nenhuma | D1 (12 V invertido) e D2 (USB do ESP32) |
| Driver na partida | sem resistor | R1 mantém desligado |

O firmware não precisa mudar.

## Conectores
| Conector | Pino 1 | Pino 2 | Pino 3 | Pino 4 |
|---|---|---|---|---|
| J1, 12 V | +12 V | GND | | |
| J2, motor | A+ vermelho | B+ preto | B- azul | A- verde |
| J3, sensor | 3,3 V | GND | SDA | SCL |
| J4, servo | sinal | +5 V | GND | |

## Conferir antes de fabricar
1. Imprima `gabarito-1x1.pdf` em 100% e encaixe os módulos. A distância entre as fileiras da SuperMini (15,24 mm) veio de fontes na internet, e a do primeiro pino à borda do USB (1,9 mm) é suposição.
2. Compare os nomes impressos nos módulos com o esquema. SuperMini, vista pelo lado dos componentes com o USB para cima: à direita 5V, G, 3.3, 4, 3, 2, 1, 0; à esquerda 5, 6, 7, 8, 9, 10, 20, 21. Driver, vista de cima com EN no canto superior esquerdo: EN, MS1, MS2, UART, pino 5, CLK, STEP, DIR; à direita VM, GND, 2B, 2A, 1A, 1B, VIO, GND.
3. Se a UART do seu driver sai no quinto pino, feche JP1. Feche JP2 só se o sexto pino for CLK e o fabricante pedir CLK em GND.
4. Motor desligado e multímetro em ohms: vermelho com verde e preto com azul devem dar perto de 4 ohms. As cores e a posição no plugue foram lidas de uma foto. Se for diferente, troque os terminais no plugue.
5. O sentido de giro pode inverter em relação à montagem atual. Nesse caso, troque vermelho e verde no plugue.

## Montagem
- A SuperMini vai no verso, com os componentes virados para o rasgo. O resto fica na frente, virado para a tampa.
- Solde o driver com a barra de pinos comum. Com o dissipador, o conjunto calculado chega a cerca de 15,4 mm acima da placa; a altura do dissipador é suposta.
- Primeira energização: sem driver, SuperMini, servo e sensor, com 12 V limitados a uns 200 mA. Meça 5 V no pino do meio de J4 em relação ao GND. Só depois, com tudo desligado, solde os módulos.
- Nunca ligue ou desligue o motor com a placa energizada.

## Encaixe na caixa
Coordenadas do modelo 3D, com origem no eixo do pivô: a face do verso apoia em Z -27. Furos oblongos M2 em (1,9; -21,4), (40,1; -21,4) e (1,9; -51,1). A base atual não tem os ressaltos para esses parafusos.

## O que foi verificado
- Regras de projeto do KiCad: nenhum erro elétrico nem de espaçamento, nenhuma ligação faltando. Sobra um aviso de texto cortado na serigrafia; o relatório também avisa que as bibliotecas de footprints não estavam configuradas onde rodou.
- Ligações extraídas do cobre: as 25 redes são iguais às do esquema.
- A verificação elétrica (ERC) do editor de esquema não foi rodada: a linha de comando do KiCad 7 não a oferece. No editor, use Inspecionar > Verificador de regras elétricas.

## Fontes
- TMC2209: https://learn.watterott.com/silentstepstick/pinconfig/tmc2209/ e https://neo.bttwiki.com/en/docs/accessories-docs/tmc-driver/tmc-2209/
- SuperMini: https://projedefteri.com/en/blog/esp32-c3-supermini-pinout-guide/ e https://github.com/NNTin/CanFactory/pull/72
- R-78E5.0-1.0: https://www.farnell.com/datasheets/2787646.pdf
- Motor 17HS4023: https://abra-electronics.com/electromechanical/motors/stepper-motors/nema-17/mot-17hs4023-17hs4023-nema-17-43mm-1.8a-dual-phase-stepper-motor-1.8.html
