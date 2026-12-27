# Переключатель Windows ↔ Linux для TWRP

**Для чего.** Windows и Linux используют разные `boot` и `dtbo`. Архив меняет их, не трогая данные обеих систем, и сохраняет прежние на microSD.

**Текущие архивы**

Скачать: [Windows](https://github.com/korryasdlerto-lgtm/Samsung-M52-5G-Windows/releases/download/switch-v7/m52xq-switch-to-windows-v7-uefi-v14.zip), [Linux](https://github.com/korryasdlerto-lgtm/Samsung-M52-5G-Windows/releases/download/switch-v7/m52xq-switch-to-linux-v3-universal.zip). Как пользоваться: [УСТАНОВКА.md](../../docs/УСТАНОВКА.md#две-системы-windows-и-linux-или-android).

| Архив | Что внутри |
|---|---|
| `m52xq-switch-to-windows-v7-uefi-v14.zip` | UEFI v14 (`e0addfa2…`) и dtbo Windows (`fb9dbf32…`) |
| `m52xq-switch-to-linux-v3-universal.zip` | образов нет, возвращает последний сохранённый Linux |

Архив для Windows должен нести тот же UEFI, что и установочный. Старые UEFI (v5 и раньше) не брать: в них нет исправления порчи памяти и поддержки камер.

**Сборка архива для Windows** (в `banner.txt` текст, который TWRP покажет первым: название и версия, состав, автор, адрес репозитория):

```bash
python3 make-switch-zip-v4.py windows m52xq-switch-to-windows-v7-uefi-v14.zip \
  --boot boot-v14.img --dtbo dtbo-windows.img --banner banner.txt \
  --uefi-note 'release 2026-12-26 v14'
```

**Проверка в TWRP без записи в разделы:**

```bash
adb shell 'unzip -p /external_sd/Win11/m52xq-switch-to-windows-v7-uefi-v14.zip META-INF/com/google/android/update-binary > /tmp/ub; /sbin/sh /tmp/ub 3 3 /external_sd/Win11/m52xq-switch-to-windows-v7-uefi-v14.zip --check-only 3>/tmp/ub.log; cat /tmp/ub.log'
```

Если Windows уже установлена, архив отвечает `windows is already installed` и ничего не пишет: обновить им UEFI нельзя, это делается прошивкой `boot`.

**Версии скриптов.** v4 = v3 и шкала прогресса в TWRP: копирование и проверка идут частями по 4 МБ, проверки и условия отказа прежние. v3 = v2 и шапка из архива. `make-switch-zip.py`, `make-switch-zip-v2.py`, `make-switch-zip-v3.py` и их `update-binary` оставлены для истории.

Принцип работы: `docs/ИНСТРУКЦИЯ.md`, раздел «Универсальный переключатель Windows ↔ Linux v2».
