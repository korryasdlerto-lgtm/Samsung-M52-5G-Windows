# Прошивка Wi-Fi (WPSS) через UEFI

**Для чего.** TrustZone принимает только ту прошивку WPSS, с которой работает Linux на этом телефоне. `uefipil-m52-wpss.cfg` говорит UEFI, что загрузить, `wpss-linux-working.SHA256SUMS` — хеши подходящих файлов.

```bash
python3 check-uefipil.py images/uefi-m52xq-xxx.img     # есть ли настройка в образе
```

Разбор и проверка: `docs/ИНСТРУКЦИЯ.md`, раздел 23.
