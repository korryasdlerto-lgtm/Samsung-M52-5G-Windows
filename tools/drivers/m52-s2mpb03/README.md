# m52s2mpb03: питание камер (S2MPB03)

**Для чего.** Датчики камер M52 питает отдельная микросхема Samsung S2MPB03 (I2C, адрес 0x56). У Qualcomm и у A52s такого драйвера нет, без питания датчики не отвечают.

**Как работает.** При включении камеры драйвер ставит напряжения из Linux-порта и включает нужные линии, при выключении снимает. GPIO 15 включает внешние 2,8 В для IMX258. Какие камеры питать, задают параметры `CamPower`, `CamPowerFront`, `CamPowerMain`, `CamPowerMacro` в `Services\m52s2mpb03\Parameters`.

```bash
bash build.sh . out       # toolchain и wdk рядом, см. раздел 3.1 общего документа
```

```bat
pnputil /add-driver m52s2mpb03.inf /install
reg add HKLM\SYSTEM\CurrentControlSet\Services\m52s2mpb03\Parameters /v CamPower /t REG_DWORD /d 1 /f
reg query HKLM\SYSTEM\CurrentControlSet\Services\m52s2mpb03\Parameters
```

Нормально: `ChipId` = 2, `ReadStatus` = 0. Нужен UEFI v11 или новее. Не обращайтесь к шине SE1 I2C. Подпись и откат: [docs/УЗЛЫ-И-ДРАЙВЕРЫ.md](../../../docs/УЗЛЫ-И-ДРАЙВЕРЫ.md), раздел 3.
