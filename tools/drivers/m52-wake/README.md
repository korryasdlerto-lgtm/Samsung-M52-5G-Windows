# m52wake: включение экрана при звонке во сне

**Для чего.** Во сне Windows не разрешает обычной программе включить экран: программный ввод и `SC_MONITORPOWER` игнорируются. Может только ядро.

**Как работает.** Служба ядра без железа и INF. По команде от `m52phone` вызывает `PoSetSystemState` с признаком «пользователь здесь». Запускается только на время звонка или SMS.

```bash
bash build.sh out         # toolchain и wdk рядом
```

```bat
copy m52wake.sys C:\Windows\System32\drivers
sc create m52wake type= kernel start= demand binPath= System32\drivers\m52wake.sys DisplayName= "m52 wake screen"
```

Проверка: усыпить телефон кнопкой и позвонить на него; в журнале `C:\m52phone\m52phone.log` строка `wake driver: flags 4 ok 0`. Откат: `sc delete m52wake`. Настройки сна: [docs/УЗЛЫ-И-ДРАЙВЕРЫ.md](../../../docs/УЗЛЫ-И-ДРАЙВЕРЫ.md), раздел 11.
