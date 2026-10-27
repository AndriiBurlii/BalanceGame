# BalanceGame

Бурлій Андрій Євгенійович, ІО-32. Гра на STM32C031C6: три послідовні цілі 0°, +15°, -15°, по 3 с неперервного утримання за 20 с раунду. Потенціометр фіксує складність на гру; кнопка починає або перериває спробу. MPU6050, ADC і GPIO працюють в одній HAL-прошивці.

```sh
make build
make test sanitize
make test-linux
make coverage
python3 tools/verify.py
```

Середовище: Ubuntu 24.04, Docker, STM32 HAL, Wokwi. Локально перевірено Docker Linux aarch64 на macOS, ARM GCC 10.3.1; база контейнера Ubuntu 22.04 із методички. Дві чисті збірки ELF/HEX/BIN і host-тести пройшли; App/Devices coverage 99,42% рядків, 94,77% гілок. [Фактичні результати](docs/validation/result.json).

Wokwi не запустився через прострочену наявну ліцензію. Нові VCD, PulseView, ADC/GPIO-вимірювання, captured vector та відеозвіт ще відсутні. Повну готовність ЛР1/ЛР2 не підтверджено. [Незавершені сигнальні перевірки](docs/captures/README.md).

Після запуску UART: `calibrate`, потім `start`; під час гри `abort`. `status` показує стан, `export` передає snapshot останніх 32 результатів RAM. `bringup` поза грою перевіряє tick/LED; `probe` читає ID, `imuaddr 0x69` створює NACK, `imuaddr 0x68` повертає адресу й вимагає нового calibrate. Reset очищає історію. Постійне сховище FR-15 відкладено до ЛР3.

[PRD](docs/PRD.md) · [Архітектура](docs/architecture.md) · [Компоненти](docs/hardware-components.md) · [Pinout](docs/pinout.md) · [Тести](docs/test-plan.md) · [ЛР1 PDF](docs/Системне_програмування_Лабораторна_робота_1_ІО-32_Андрій_Бурлій.pdf) · [ЛР2 PDF](docs/lab2/Системне_програмування_Лабораторна_робота_2_ІО-32_Андрій_Бурлій.pdf)

HAL/CMSIS/Core походять із дозволеного SP-Boilerplate і [stm32-hello-wokwi](https://github.com/wokwi/stm32-hello-wokwi), ліцензії збережено. MPU-драйвер, board-адаптер та універсальні інструменти перевірки продовжують локальну базу; App/game, pose, history, button і тести правил є окремою реалізацією BalanceGame. [Межі наступних робіт](docs/lab-plan.md).
