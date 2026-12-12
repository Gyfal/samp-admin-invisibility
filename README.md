# Admin Invisibility for open.mp

[English](#english) · [Русский](#русский) · [Build / Сборка](#build--сборка)

## English

This plugin lets server admins turn invisible. You can still see nearby players, but they can't see you in the game or on the radar. Your name stays on the player list (Tab).

### Turn it on or off

Log in as an RCON admin. While on foot, type **`/invisibility`** to hide. Type it again to become visible. Getting into a vehicle also makes you visible.

### Install

1. Copy `admin_invisibility.dll` (Windows) or `admin_invisibility.so` (Linux) to the server's `components/` folder.
2. Copy `invisibility.amx` to `filterscripts/`.
3. In `config.json`, add `"filterscripts/invisibility"` to `pawn.side_scripts`. If you already have a nonempty `components` list, add `"admin_invisibility"` to it.
4. Restart the server.

## Русский

Плагин позволяет администраторам сервера становиться невидимыми. Вы видите игроков рядом, а они не видят вас ни в игре, ни на радаре. Ваше имя остаётся в списке игроков (Tab).

### Как включить и выключить

Войдите как RCON-администратор. Когда вы пешком, введите **`/invisibility`**, чтобы стать невидимым. Повторите команду, чтобы снова стать видимым. Если сесть в транспорт, невидимость выключится сама.

### Как подключить к серверу

1. Скопируйте `admin_invisibility.dll` (Windows) или `admin_invisibility.so` (Linux) в папку сервера `components/`.
2. Скопируйте `invisibility.amx` в `filterscripts/`.
3. В файле `config.json` добавьте `"filterscripts/invisibility"` в массив `pawn.side_scripts`. Если в массиве `components` уже есть записи, добавьте туда `"admin_invisibility"`.
4. Перезапустите сервер.

## Build / Сборка

**EN** · Install CMake 3.20+, a C++17 compiler and `pawncc`. Place the [open.mp source](https://github.com/openmultiplayer/open.mp) matching your server and [omp-stdlib](https://github.com/openmultiplayer/omp-stdlib) next to this project. Run the commands from the project root. Match the server architecture.

**RU** · Установите CMake 3.20+, компилятор C++17 и `pawncc`. Рядом с папкой проекта разместите [исходники open.mp](https://github.com/openmultiplayer/open.mp) версии вашего сервера и [omp-stdlib](https://github.com/openmultiplayer/omp-stdlib). Выполните команды из корня проекта. Разрядность сборки должна совпадать с сервером.

```sh
git -C ../open.mp submodule update --init --recursive
```

**Windows x86 · Visual Studio 2022** → `build/Release/admin_invisibility.dll`

```sh
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 -DOPENMP_SOURCE_DIR=../open.mp
cmake --build build --config Release --target admin_invisibility
```

**Linux x86 · Clang + g++-multilib** → `build/admin_invisibility.so`

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32 -DOPENMP_SOURCE_DIR=../open.mp
cmake --build build --target admin_invisibility
```

**Pawn · Windows / Linux** → `build/invisibility.amx`

```sh
pawncc pawn/filterscripts/invisibility.pwn -ipawn/include -i../omp-stdlib -obuild/invisibility.amx
```
