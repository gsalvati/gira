# Modelo 3D do Gira

Versão nesta pasta: **v1**, que reproduz o toca-discos que funciona hoje, a partir dos STL em [`assets/stl`](../assets/stl).

| Pasta ou arquivo | O que é |
|---|---|
| `modelo-editavel/` | A fonte: medidas e sequência de construção de cada peça, em texto. É aqui que o git mostra o que mudou. |
| `modelo-editavel/mestre.part.txt` | Medidas compartilhadas entre as peças. |
| `modelo-editavel/main.asm.txt` | A montagem. |
| `STEP/` | Uma peça por arquivo, para abrir em qualquer programa de CAD. |
| `STL/` | Uma peça por arquivo, para imprimir. |
| `Gira_completo.step` | A montagem inteira, com motor e eletrônica como referência de espaço. |

A fonte abre no editor de modelos 3D do Claude, onde o modelo foi feito. STEP e STL são exportados dela, então não os edite à mão: mude a fonte e exporte de novo.

## Material
Prato, pernas, apoio das pernas e tampa da base do braço em ABS. As outras peças impressas em PLA.

## Como as versões funcionam
- A pasta guarda sempre uma versão só. As anteriores ficam no histórico do git, sem cópias como `v2` ou `final`.
- Cada mudança entra por um pull request, com a fonte, os STEP e os STL juntos, e uma linha na tabela abaixo.

| Versão | Data | O que mudou |
|---|---|---|
| v1 | 2026-12-24 | Primeira versão refeita. Reproduz as peças publicadas em `assets/stl`. |
