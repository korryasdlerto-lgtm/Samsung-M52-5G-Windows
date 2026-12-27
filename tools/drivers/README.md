# Драйверы

Что для чего, чем заменяет заводской драйвер, сборка, установка и откат: [docs/УЗЛЫ-И-ДРАЙВЕРЫ.md](../../docs/УЗЛЫ-И-ДРАЙВЕРЫ.md).

**Стоят в архиве v1-v5:** `m52-synaptics-tcm` (тач), `m52-audio` (звук), `sm5714-v7` (зарядка, OTG), `m52-flash` (вспышка), `m52-s2mpb03` (питание камер), `m52-wake` (экран при звонке), `gpu-qcdx-patches` (видео), `remotefs-fsg` (модем), `qcsensors-light` (датчик света), `m52-pil` (адреса прошивок), `m52-gpu-fw`; в UEFI — `m52-reboot-mode`.

**Пробные, для повторения пути:** `m52-apr-probe`, `m52-amp-probe`, `m52-tone-probe`, `m52-melody-probe`, `m52-codec-probe`, `m52-mic-probe`, `m52-ear-probe`, `m52-reset-pause`, `m52-uefi-touch`. Их вместе с `m52-audio` не ставят: они обращаются к тому же железу.

**Прежние версии:** `sm5714-otg`, `sm5714-afc`.
