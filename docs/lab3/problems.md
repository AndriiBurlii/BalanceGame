# Фактичні проблеми ЛР3

Комітів у цій роботі немає за умовою виконання. Версія й хеші джерел наведені в metrics/build-ready-manifest.json, тому посилання на неіснуючі коміти не використовуються.

| Симптом | Причина | Виправлення та доказ |
|---|---|---|
| `score_store.h` відхилено check_project | Старий whitelist не знав нового portable модуля | Store віднесено до App, явно додано тільки власний header у whitelist. host-initial.log та check_project.py |
| Linker overflow 1192 B | Поєднання gameplay, float, HAL, storage та perf перевищило C031 32 КиБ | -Os/LTO; збережено MCU. build-initial.log, build-ready.log |
| LTO дав undefined `_sbrk` | Hook бібліотеки викликався зі зовнішнього newlib object і був прихований оптимізатором | Позначено hook used/externally_visible, узгоджено тип `_estack`. build-lto.log, build-3.log, Core/Src/sysmem.c |
| WASM host instantiation потребував env.memcpy | Clang згенерував копіювання struct initialization навіть у freestanding mode | Малий явний byte-copy у chip-api.h; model-host.log та model-host-2.log, окрема перевірка JEDEC/WIP/torn program |
| Coverage не зібрав unit_test_store | Перейменований `main` вже не має неявного return 0 мовою C | Явний return 0. coverage-2.log/coverage-3.log |
| Тест reset очікував запис після 20 мс, але history не відновилася | Перша операція містить 45 мс модельного erase, завершення result не означає durable commit | Очікування 70 мс та перевірка commit/restore. host-extended.log і host-extended-2.log. Факт указує на асинхронну семантику, не на фізичний час NOR |
| Після LTO відсутні звичайні .su файли | GCC 10.3.1 не залишив їх у цій конфігурації | Збережено post-LTO DWARF CFI через stack_frames.py; max frame не називається повною глибиною. stack-static.json. Watermark ще потрібен |

29.10.2026 власний пілот 26ab8fc99bb6 дав UART/VCD та watermark1188B, але не пройшов допуски часу й NOR. STAT loop max4294901807us є регресом приблизно65536us. Після45ms модельного erase журнал перейшов у fault без commit. Докладні raw/hash у captures/lab3/pilot-20261029. Діагностичне виправлення68a6a56ac4d3 вибирає TIM3 epoch за SysTick та додає nor trace; його MCU-перевірка ще не виконана. S1/S2/S3 і power scenarios відкриті; host3600с цього не замінює.


01.11.2026: на ELF 97fd48b7… безперервний S2 3634 с підтверджено UART/VCD, однак firmware `t_us` розійшовся з `t_ms` приблизно на 977,5 мс, а заявлений період IMU перевищив незалежний максимум GPIO. Причина невідома; firmware WCET/jitter/CPU відхилено, а не виправлено припущенням. S3: 31 помилка/31 відновлення IMU, 9 непарних фронтів і 5 відкинутих TX-рядків. Під час першого комбінованого power-сценарію commit-cut не виконався через стан fault після recovery; окремий чистий запуск підтвердив модельний commit-cut. Докази: `docs/metrics/clock-review-20261101.md`, `docs/captures/lab3/remaining-8c-20261101/`. Фізичний носій не тестувався.
