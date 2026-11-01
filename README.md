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

27.10.2026 повторний запуск Wokwi на чинній ліцензії пройшов. Чотири власні записи підтвердили won/lost/aborted/invalid, ADC, кнопку, I²C ID/burst/NACK і UART; захвати переглянуто в PulseView. [VCD/SR, декоди, вимірювання та межі перевірки](docs/captures/README.md). Захоплений burst додано до тесту драйвера, macOS/Linux і sanitizer повторно пройдено. Обов'язкове відео з голосом студента ще відсутнє, повну готовність до здачі не заявлено.

Після запуску UART: `calibrate`, потім `start`; під час гри `abort`. `status` показує стан, `export` передає snapshot останніх 32 результатів. `bringup` поза грою перевіряє tick/LED; `probe` читає ID, `imuaddr 0x69` створює NACK, `imuaddr 0x68` повертає адресу й вимагає нового calibrate.

ЛР3 в роботі: додано SPI NOR журнал результатів, CRC32 та окремий commit, відновлення history без відновлення незавершеної гри. `persist queued=1` означає чергу; тільки `committed=1` підтверджує readback. Новий start потребує справного носія та місця в черзі. `stats` дає snapshot часу/джитеру/пам'яті, `stats reset` починає вимірювальне вікно. C031 не має DWT, використано TIM3. [Задачі](docs/tasks.md), [метрики та їхня достовірність](docs/metrics/README.md), [обмеження](docs/limitations.md), [сценарії для ЛР4](docs/baseline-lab4.md).

NOR і генератор тестових PA1-подій у Wokwi є [власними відкритими моделями](sim/README.md). На збірці `8c18e6c37d99` зібрано S1, безперервний S2 3634 с MCU, S3 та модельні обриви erase/body/commit. S3 виявив 31 помилку IMU і 9 непарних фронтів; мікросекундна статистика не узгоджується з незалежним GPIO і потребує діагностики. Це результати моделювання, не фізичної flash. Команди та український сценарій демонстрації — у [GUIDE.md](GUIDE.md); відео ще не записано. [Обмеження та докази](docs/limitations.md).

[PRD](docs/PRD.md) · [Архітектура](docs/architecture.md) · [Компоненти](docs/hardware-components.md) · [Pinout](docs/pinout.md) · [Тести](docs/test-plan.md) · [ЛР1 PDF](docs/Системне_програмування_Лабораторна_робота_1_ІО-32_Андрій_Бурлій.pdf) · [ЛР2 PDF](docs/lab2/Системне_програмування_Лабораторна_робота_2_ІО-32_Андрій_Бурлій.pdf)

HAL/CMSIS/Core походять із дозволеного SP-Boilerplate і [stm32-hello-wokwi](https://github.com/wokwi/stm32-hello-wokwi), ліцензії збережено. MPU-драйвер, board-адаптер та універсальні інструменти перевірки продовжують локальну базу; App/game, pose, history, button і тести правил є окремою реалізацією BalanceGame. [Межі наступних робіт](docs/lab-plan.md).
