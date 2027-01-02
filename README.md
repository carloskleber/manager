# Manager

Gerenciador de tarefas mínimo para Windows 11: um único `manager.exe`, sem instalador, sem administrador e só com DLLs do próprio Windows.

- **Uso:** gráfico de CPU, memória física e GPU, em %.
- **Temperatura:** gráfico da CPU e da GPU, em °C.
- **Tabela:** os 5 processos mais intensos por CPU, memória ou E/S. Clique no cabeçalho da coluna para mudar o critério.
- **Intervalo:** coleta a cada 0,5, 1, 2, 5 ou 10 s.
- **Janela de tempo:** 1, 5, 15 ou 60 min, ou 24 h.
- **Dado:** valor instantâneo ou média móvel dos últimos 2 a 5 valores, nos gráficos, na legenda e na tabela.

As preferências ficam em `%APPDATA%\Manager\config.ini`.

## O que cada medida significa

- **GPU:** a dedicada, quando houver; senão, a integrada. O uso é o do motor mais ocupado, como no Gerenciador de Tarefas.
- **Temperatura da CPU:** o Windows só expõe o sensor real a um driver, que exige administrador. O programa usa, nesta ordem:
  1. a zona térmica ACPI, se a máquina tiver uma e ela variar (rótulo "Zona térmica");
  2. a temperatura da GPU integrada, que fica no mesmo chip (rótulo "Temperatura do chip");
  3. "indisponível".
- **E/S:** bytes lidos e escritos pelo processo em qualquer dispositivo, não só em disco. O contador só de disco exige administrador.
- **CPU:** tempo ocupado. Pode diferir do Gerenciador de Tarefas, que pondera pela frequência.

## Compilar

Com Visual Studio 2022 ou posterior e CMake:

    cmake -S . -B build -A x64
    cmake --build build --config Release
    ctest --test-dir build -C Release

O programa sai em `build\Release\manager.exe`. O build falha se ele passar de 200 KB.

No Linux, só para conferência, com MinGW-w64: `cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

## Organização

- `src/core/`: séries, média móvel e seleção de processos, em C++ portátil e testado.
- `src/win/`: coleta, desenho em GDI e janela.
- `tools/sonda.cpp`: programa de console que mostra o que a máquina permite medir. Grava `sonda.txt`, com nomes de processos.
- `tools/previa.cpp`: desenha a janela com dados simulados num BMP.
