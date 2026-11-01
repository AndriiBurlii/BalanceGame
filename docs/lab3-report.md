# ЛР3 BalanceGame: технічні результати

Бурлій Андрій Євгенійович, ІО-32. Стан 01.11.2026: S1, S2, S3 і модельні fault-перевірки виконано у Wokwi на збірці 8c; мікросекундна статистика залишається непідтвердженою, фізичного випробування не було.

## Реалізація

Один super loop, цілі 0/+15/-15°, hold 3000 мс, round 20000 мс. Додано SPI NOR W25Q32 subset, 3 сектори, 32-byte GameResult з CRC32 та окремим commit. Readback відрізняє queued від committed. Черга 4 результати, start при несправному/переповненому носії заборонено; abort лишається доступним. Відновлюються last-32 та номер гри, еталон і незавершена гра не відновлюються.

TIM3 1 МГц замінює непридатний для C031 приклад DWT. EXTI timestamp PA1, UART RX timestamps, GPIO probes, статистика tasks/loop/jitter/missed/latency та stack/heap hooks додані. [Повний перелік задач](tasks.md), [схема](lab3/superloop.pdf), [архітектура](architecture.md). [Моделі NOR та PA1](../sim/README.md) є власними fault-injection моделями, їхню спільну роботу з MCU перевірено в Wokwi, не на фізичній платі.

## Історичні host-перевірки та збірка 26ab

Build ID `26ab8fc99bb6`, ELF SHA256 `56089ed7131ae2b85b6fffbd89f0539dc9ef901a3a0dbb720f03106ab4922cdb`. Дві збірки збіглися за ELF/HEX/BIN, [хеші](metrics/build-repeatability.json). Збірка ARM GCC 10.3.1, -Os/LTO, 48 МГц, UART 115200 8N1. Фактичні host-перевірки macOS arm64 і Linux aarch64 у Docker із Ubuntu 22.04 з зафіксованого Dockerfile; запуск цієї версії на Ubuntu 24.04 окремо не підтверджено.

| Перевірка | Підтверджений результат | Межа |
|---|---|---|
| C host suites + ASan/UBSan | PASS на macOS/Linux | Не тест HAL/MCU |
| Store | 500 записів, ротація, last-32, 32 torn prefixes, 32 corrupt bytes, overflow/recovery PASS | Host NOR backend |
| Runtime | 3600 логічних с, 180000 IMU, 120 committed lost games, last-32 після restart PASS | Не година MCU S2 |
| Injected load | Задано 3 мс read / 1 мс period: n=100, max=3000 us, missed=297, jitter max=3000 us | Навмисна host-модель, не I²C timing |
| WASM NOR | JEDEC/WEL/WIP/program/read/cut/erase PASS | Host Chips API stub, не Wokwi |
| Coverage App/Devices | 266/267 рядків, 99,63%; 253/290 напрямків, 87,24% | HAL/board/runtime не входять |

## Пам'ять історичної збірки 26ab

Flash 31300/32768 B, запас 1468. RAM regions з резервами 9064/12288 B, запас 3224. Data=112 B, bss=6388 B, разом 6500; heap/stack placeholder з alignment 2564 B, MSP reserve 2048, heap reserve 512. Size grouping text=31180/data=120/bss=8952 не є runtime usage.

Найбільші RAM objects TX 2048, RX timestamps 1024, perf tables 2×560, history 524, export snapshot 520 B. [Секції](metrics/sections-current.txt), [символи](metrics/symbols-current.txt). [Фінальний DWARF CFI](metrics/stack-static-current.json): line/main по 288 B, bus_write 272 B, printf worker 152 B. Це frame sizes, не повний call-chain bound. Runtime watermark і heap high-water відсутні.

## Статуси та відкриті експерименти

Для збірки `8c18e6c37d99` S1 охопив 90,395 с, S2 — 3 634 000 мс MCU з незалежним декодом UART у VCD і 121 підтвердженим записом у модель. S3: 434 фронти кнопки, 425 пар фронт–реакція, 306 парних фронтів під час 54 завершених export; дев’ять фронтів не мають пари за правилом аналізатора. Зареєстровано 31 помилку IMU і 31 відновлення, 5 втрачених TX-рядків. Граничні режими 2 і 1 мс дали пропуски; модельні обриви erase/body/commit перевірено. Це результати Wokwi, не фізичної flash.

Мікросекундна статистика розходиться з незалежним GPIO; причина не встановлена, тому firmware WCET/jitter/CPU не підтверджені. Деталі — [аналіз часу](metrics/clock-review-20261101.md) і [результати S3 та fault](captures/lab3/remaining-8c-20261101/results.json).

[Відтворювані сценарії та baseline](baseline-lab4.md), [методика й визначення CPU](metrics/README.md), [шість обмежень із походженням доказів і RTOS-гіпотезами](limitations.md), [фактичні проблеми](lab3/problems.md). RTOS не реалізовано, необхідність ОС за виміряними максимумами ще не встановлено.

Логи не переносяться з інших проєктів або ЛР2. [Provenance](metrics/pre-gui-provenance.json) відокремлює історичні hash входів і headless-тести від подальших MCU-результатів. Фото фізичного стенда, апаратні відмови та відео з голосом не створювались і не заявляються.
