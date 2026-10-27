# ЛР2: компоненти й правила BalanceGame

Бурлій Андрій Євгенійович, ІО-32. [PDF-звіт](lab2/Системне_програмування_Лабораторна_робота_2_ІО-32_Андрій_Бурлій.pdf).

Реалізовано окремий автомат countdown/round/result, три цілі, часові межі, калібрування, debounce, RAM-історію та порційний export. [Component diagram](lab2/components.png) і [фактичний host trace](lab2/host-trace.png) описують код; trace не є сигналом Wokwi.

Чотири suites пройшли на macOS і Linux із ASan/UBSan. Gcov App/Devices: 172/173 рядки (99,42%), 163/172 напрямки гілок (94,77%). [Логи](validation/), [критерії](test-plan.md).

Нова HAL-прошивка зібрана, але Wokwi відмовив через прострочену ліцензію. Незалежні I²C/UART/ADC/GPIO-захвати, PulseView, реальний captured vector, часові цілі реакції та відео не підтверджено. [План завершення](captures/README.md). Постійне збереження FR-15 належить до ЛР3; RAM і UART export його не забезпечують.
