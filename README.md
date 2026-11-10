# BalanceGame

ЛР4: додано кандидат FreeRTOS V11.1.0 для Cortex-M0+. Найменша досліджена конфігурація повної програми потребує 36212 B Flash за доступних 32768 B, тому повний ARM ELF не отримано. Host-перевірки правил гри та окремі вимірювання ядра наведено зі своїми межами застосування. [Організація задач](docs/rtos-design.md). Стенди `DIAG=1` вимірюють роботу ядра окремо від прикладної гри. Результати вимірювань та звіт ЛР4 зберігаються в локальних `Lab04/Work` і `Lab04/Reports`.

> Локальні зміни після вимірів: ADC та I²C timing перероблено; наведені нижче Wokwi результати стосуються старого ELF `4bb2abefc34f…`, не поточної робочої прошивки. Новий ELF потребує окремої runtime-перевірки.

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

ЛР3: SPI NOR журнал результатів має CRC32, окремий commit і відновлення history без відновлення незавершеної гри. `persist queued=1` означає чергу; тільки `committed=1` підтверджує readback. `stats reset` починає вимірювальне вікно. [Задачі](docs/tasks.md), [результати та межі](docs/metrics/current-lab3.md), [сценарії для ЛР4](docs/baseline-lab4.md).

NOR і генератор PA1 у Wokwi — [моделі](sim/README.md), не фізичне обладнання. Для поточної прошивки результати S1/S3, стан годинного S2 та незакриті часові межі наведено в [доказах і обмеженнях](docs/metrics/current-lab3.md). Попередній годинний запуск належить іншому ELF.

[PRD](docs/PRD.md) · [Архітектура](docs/architecture.md) · [Компоненти](docs/hardware-components.md) · [Pinout](docs/pinout.md) · [Тести](docs/test-plan.md) · ЛР1 PDF · [ЛР2 PDF](docs/lab2/Системне_програмування_Лабораторна_робота_2_ІО-32_Андрій_Бурлій.pdf)

HAL/CMSIS/Core походять із дозволеного SP-Boilerplate і [stm32-hello-wokwi](https://github.com/wokwi/stm32-hello-wokwi), ліцензії збережено. MPU-драйвер, board-адаптер та універсальні інструменти перевірки продовжують локальну базу; App/game, pose, history, button і тести правил є окремою реалізацією BalanceGame. [Межі наступних робіт](docs/lab-plan.md).


## Звіти та виміряна прошивка

- [ЛР3: фінальний звіт](docs/lab3/Системне_програмування_Лабораторна_робота_3_ІО-32_Андрій_Бурлій.pdf)
- [ЛР4: фінальний звіт](docs/lab4/Системне_програмування_Лабораторна_робота_4_ІО-32_Андрій_Бурлій.pdf)

[Конфігурація Wokwi](wokwi.toml) запускає виміряну діагностичну збірку ядра FreeRTOS ([ELF](docs/firmware/lab4/firmware.elf), [HEX](docs/firmware/lab4/firmware.hex)).
