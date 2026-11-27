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

27.10.2026 повторний запуск Wokwi на чинній ліцензії пройшов. Чотири власні записи підтвердили won/lost/aborted/invalid, ADC, кнопку, I²C ID/burst/NACK і UART; захвати переглянуто в PulseView. [VCD/SR, декоди, вимірювання та межі перевірки](docs/captures/README.md). Захоплений burst додано до тесту драйвера, macOS/Linux і sanitizer повторно пройдено.

Після запуску UART: `calibrate`, потім `start`; під час гри `abort`. `status` показує стан, `export` передає snapshot останніх 32 результатів RAM. `bringup` поза грою перевіряє tick/LED; `probe` читає ID, `imuaddr 0x69` створює NACK, `imuaddr 0x68` повертає адресу й вимагає нового calibrate. Reset очищає історію. Постійне сховище FR-15 відкладено до ЛР3.

[PRD](docs/PRD.md) · [Архітектура](docs/architecture.md) · [Компоненти](docs/hardware-components.md) · [Pinout](docs/pinout.md) · [Тести](docs/test-plan.md) · [ЛР1 PDF](docs/Системне_програмування_Лабораторна_робота_1_ІО-32_Андрій_Бурлій.pdf) · [ЛР2 PDF](docs/lab2/report.pdf)

HAL/CMSIS/Core походять із дозволеного SP-Boilerplate і [stm32-hello-wokwi](https://github.com/wokwi/stm32-hello-wokwi), ліцензії збережено. MPU-драйвер успадковано зі спільної бази ЛР2. Він побайтово збігається з [SpinWatch](https://github.com/FA1RY2412/SpinWatch/blob/8361b0fd029deb187191f1003d6ad04d2d4eac06/firmware/Devices/mpu6050.c) та [LabWatch](https://github.com/StasDobranovskyi/LabWatch/blob/9d174589d4ecbdcb13a68672b962576d9758063f/firmware/Devices/mpu6050.c). Адаптер плати походить із тієї ж бази та містить зміни для кнопки й маркерів BalanceGame; App/game, pose, history, button і тести правил є окремою реалізацією BalanceGame. [Межі наступних робіт](docs/lab-plan.md).
