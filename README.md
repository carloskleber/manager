# Manager

Gerenciador de tarefas mínimo para Windows 11: um único `.exe`, sem instalador e sem administrador.

Em construção. Por enquanto existe só a **sonda**, um programa de console que confere quais medidas podem ser lidas por um usuário comum (memória, CPU, GPU dedicada, temperaturas e processos).

    sonda.exe [amostras] [intervalo em ms]

O padrão é 10 amostras a cada 1000 ms. O resultado aparece na tela e em `sonda.txt`, na pasta atual. O arquivo contém nomes de processos.

## Compilar

Com Visual Studio 2022 ou posterior e CMake:

    cmake -S . -B build -A x64
    cmake --build build --config Release

O programa sai em `build\Release\sonda.exe`.

No Linux, só para conferência, com MinGW-w64: `cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.
