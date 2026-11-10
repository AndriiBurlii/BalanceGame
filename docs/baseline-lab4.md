# Базова лінія BalanceGame для ЛР4

Поточний source ID `1fbb5f290019`, ELF SHA-256 `a6561cd7a862479ae28f6ebc5d812ce75d49897a4b14d37113a2f697ce85f2e2`. Стан доказів і обмеження наведено у [current-lab3.md](metrics/current-lab3.md). S2 завершено: 3 634 095 мс MCU без reset, 121 результат і 121 commit; IMU missed=0, game missed=9860. ЛР4 не реалізовано.

## Незмінні умови порівняння

STM32C031C6, 48 МГц, MPU6050 I²C PB8/9, ADC PA0, кнопка PA1, LED PA5, UART2 PA2/3 115200 8N1, SPI1 PB3/4/5 CS PA8. Модель NOR та fixture у sim/ мають ті самі source/binary hashes в обох роботах. SysTick для часу, ті самі GPIO probes, -Os, однакова політика телеметрії. Окремо записати накладні витрати instrumentation та RTOS ticks/ISR. Використати source hash і ELF hash, а не тільки незмінний Git HEAD.

## Запуск

Відкрити репозиторій, виконати `make build`, `make -C sim`, Wokwi Start. Перевірити source ID, хеш ELF, банер `storage=SPI_NOR ready=1` та IMU/ADC. Не змінювати MCU або ліцензію. Нові результати пов'язувати з фактичним ELF.

Створити власне Python оточення з pyserial 3.5 поза Git-коренем у Lab03/Work. Для кожного сценарію, з окремим новим ім'ям UART-файлу:

```sh
python tools/run_lab3.py --port 4504 --schedule docs/metrics/scenarios/S1.json --output docs/metrics/S1-uart.log
python tools/analyze_lab3.py docs/metrics/S1-uart.log docs/metrics/S1.json
```

Замінити S1 на S2/S3/boundary/fault/power. Імена не перезаписуються. runner відраховує секунди з MCU t_ms, тому повільний симулятор не скорочує S2. Прогін із wall_limit, disconnect, нестачею статистики або MCU window<3600000000 us не зараховувати як успішну годину.

| Сценарій | Відтворення | Контроль |
|---|---|---|
| S1 | Uncalibrated, flat accelZ=1; 90+ с, жодних подій | ≥4500 IMU релізів, ADC, цикл, stack/heap |
| S2 | Calibrate, start кожні 30 с, flat означає 1 завершений раунд та lost на другому; status/export рідко; ≥3600 MCU с | ≥180000 IMU, ≥120 записів, monotonic t_ms/t_us, цілісність export і reset restore |
| S3 | Спочатку наповнити RAM history rig-джерелом. Нове вікно stats, rig + безперервні status/export 20 команд/с протягом 60 с | ≥30 фактичних PA1 фронтів/реакцій, тисячі IMU, max реакції і UART, overflow/drops, незмінність snapshot |
| Boundary | IMU period 20/10/5/2/1 мс, по 20 с кожний; load20 після | Перше пропущене виконання, jitter і час task проти періоду. Не міняти ігрові правила |
| Fault | Адреса 69 створює NACK, повернення 68, start до/після recalibrate | Invalid, retry, recovery і відсутність фальшивої готовності. Це не фізичне SDA-stuck |
| Power | Підтверджений aborted; cut body, cut commit; recover/export, MCU reset/export | Старі committed results залишаються, torn не створює won, rejected росте. PWR модель не підтверджує фізичний BOR |
| Startup | Окремий reset-relative VCD від старту до ADC/IMU/банера; сенсор неготовий створити NACK на старті окремої сесії | First valid sample, timer calibration, наступна калібровка |

У S3 на зростанні NOR_BUSY або STORE під час export вибрати не менше 30 реальних входів BUTTON, порахувати реакції RESPONSE. Не видавати число з seed генератора за число захоплених подій. Якщо план не дає 30 подій саме під час обраної довгої операції, збільшити тривалість/повторити й явно вказати вид операції. Export займає UART, CPU при цьому продовжує foreground.

Для однієї метрики звірити STAT IMU interval jitter з міжфронтовими періодами IMU_MARK у VCD на спільному вікні. STAT imu execution включає pose/game, ширина IMU_MARK лише driver read, тому ці execution times різні за визначенням. Квантування та монотонне обмеження SysTick і VCD nanosecond timestamps не означають nanosecond точність реального МК.

## Метрики та гіпотези

Поточні S1/S3: IMU 4599, missed=0 за 92 с; game missed=1 у S1. У S3 257 реакцій 30,239–34,808 мс, 232 перетинають передачу export, відкинуто 29 рядків. Flash 32580 B, RAM 9104 B. Докладно та зі статусом S2 — у current-lab3.md. Наступні два абзаци збережено як історію старої збірки `4bb2…`.

S1 на цій збірці охопив 63,337 с VCD, 3167 IMU-фронтів, game missed=6536 і deadline_misses=3166; це менше запланованих 90 с і дедлайни не виконані. S2 охопив 3634000 мс MCU без виявленого reset, 121 результат і 121 STORE у VCD; snapshot показав IMU 180350, missed=0, game missed=355454, deadline_misses=180823. S3: 35 повних export, 44 dropped рядки, два timeout IMU з відновленням, 197 співставлених із 198 фронтів кнопки, 93 під час export, p99 38,684 мс і max 39,398 мс включно з debounce. Слід порівнювати також непарні події, а не тільки пари.

Flash 31660/32768 B, RAM 9072/12288 B з резервами. Вимірювання корисного CPU, WCET і firmware jitter за TIM3 не підтверджені через розбіжність із GPIO-трасою; 100% polling означає безперервний цикл, не корисне навантаження. GPIO-маркери не охоплюють усіх задач/ISR. Для порівняння потрібен окремий валідований метод CPU і часових максимумів, повний S1 ≥90 с та окремі перевірки незакритих меж на новому ELF. `null` означає відсутній вимір, не нуль. Порівнювати reaction min/avg/max/p99 з ≥30 подій, втрати, stack і heap; максимум зіставляти з FR.

Реєстр гіпотез у limitations.md. RTOS має перевірити preemption на реальних блокувальних I²C/SPI викликах; збільшення throughput UART або фізичної flash capacity не очікується. Роздільні стеки потребують RAM, якої тут 12 КиБ. Окремо повторити простоту відновлення, незмінність правил hold і повний час startup, щоб виміряти ціну переходу.
