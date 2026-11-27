# ЛР2: компоненти й правила BalanceGame

Бурлій Андрій Євгенійович, ІО-32. [PDF-звіт](lab2/report.pdf).

Реалізовано окремий автомат countdown/round/result, три цілі, часові межі, калібрування, debounce, RAM-історію та порційний export. [Component diagram](lab2/components.png) і [фактичний host trace](lab2/host-trace.png) описують код; trace не є сигналом Wokwi.

Чотири suites пройшли на macOS і Linux із ASan/UBSan. Gcov App/Devices: 172/173 рядки (99,42%), 163/172 напрямки гілок (94,77%). [Логи](validation/), [критерії](test-plan.md).

Чотири власні запуски Wokwi підтвердили won після трьох цілей, lost за дедлайном, aborted кнопкою та invalid при NACK. Зафіксовано ADC 0/2050/4095 і незмінний активний допуск, reset RAM, відхилення нахиленої калібровки, відновлення після адреси 0x69. [Власні VCD/SR, PulseView, ручний розбір і часові вимірювання](captures/README.md). Захоплений burst дає accel=(0,250,1000) mg та roll=14036 mdeg і перевіряється test_driver. Постійне збереження FR-15 належить до ЛР3; RAM і UART export його не забезпечують.
