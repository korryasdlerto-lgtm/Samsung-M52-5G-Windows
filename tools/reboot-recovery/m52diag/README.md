# m52diag3.exe: время загрузки UEFI (только чтение)

Читает ACPI-таблицу `M52D`, которую пишет `M52RebootModeDxe` (v5f и новее), и аппаратный таймер ARM.
Показывает (мс от включения телефона): загрузку драйвера, каждое срабатывание ReadyToBoot и время проверки флага,
ExitBootServices и примерный старт ядра Windows (`cntvct` сейчас минус `GetTickCount64`).

Запуск от администратора: `m52diag3.exe`. Ничего не пишет.

Пример (v7, 2026-12-05):
```
driver entry                t=19901 ms
ReadyToBoot count 2
  #1 start t=22016 ms, took 0 ms, volumes 0 probed 0 flag -1
  #2 start t=22372 ms, took 0 ms, volumes 6 probed 1 flag 14
ExitBootServices            t=24950 ms
windows kernel start ~      t=25203 ms
```
`flag 14` = `EFI_NOT_FOUND` (флага нет, обычная загрузка).

Сборка на Linux (clang/lld из LLVM 14, без CRT):
```
llvm-dlltool -m arm64 -d kernel32.def -l kernel32.lib
clang --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-builtin -c m52diag3.c
lld-link /subsystem:console /entry:mainCRTStartup /nodefaultlib /machine:arm64 m52diag3.o kernel32.lib /out:m52diag3.exe
```
