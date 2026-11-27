# Фактична перевірка BalanceGame

Запуск 27.10.2026: `python3 tools/verify.py`. [result.json](result.json) містить фактичні часові мітки, код джерела, content ID і exit codes. [sources.json](sources.json) фіксує SHA256 входів. ELF/HEX/BIN двох чистих Docker-збірок однакові: [перший набір](build-1.sha256), [другий](build-2.sha256).

Host і Linux suites з sanitizer пройшли. [Gcov](coverage.json) стосується App/Devices, не HAL/board. Після відновлення доступності ліцензії окремо виконано [власну Wokwi-перевірку](../captures/README.md). Її сигнали й часові мітки не походять із host-моделі. [Повторна перевірка тестів із захопленим burst](captured-test-result.json) фіксує нові логи та хеші; джерела прошивки не змінювались.

`model-trace.csv` створено фактичним запуском `tools/model_trace.c` із контрольованими входами. Це host-модель, не VCD. Відтворення:

```sh
cc -std=c11 -Wall -Wextra -Werror -Ifirmware/App tools/model_trace.c firmware/App/game.c -o tests/build/model_trace
./tests/build/model_trace > docs/validation/model-trace.csv
python3 tools/plot_trace.py
```

Для графіка потрібен matplotlib. Дані CSV є первинними. Git dates не визначають час запусків.

У публічних копіях логів абсолютний шлях кореня замінено на `<project>`; часові мітки й результати збережено. Хеші оригіналів та публічних копій наведено в `log-provenance.json`. Параметр `tools/verify.py --raw-logs PATH` зберігає приватні оригінали в окремому каталозі.

[Компонентну діаграму](components.json) перевірено окремо через Flowcraft MCP: 7 модулів, 8 зв'язків, без початкових/кінцевих станів. Семантику звірено з include та викликами функцій, геометрична валідація пройшла без помилок і попереджень. Редагований JSON, налаштування та SVG/PNG/PDF збережено в `docs/lab2/`. Ця зміна документації не змінює прошивку або результати її попередніх запусків.
