# Базова лінія BalanceGame для ЛР4

Стан 28.10.2026: підготовлена bare-metal прошивка, host-перевірки та сценарії. MCU S1/S2/S3 ще не виконано для цієї версії. `null` у підсумку означає відсутність виміру, не нуль. ЛР4 не реалізується.

## Незмінні умови порівняння

STM32C031C6, 48 МГц, MPU6050 I²C PB8/9, ADC PA0, кнопка PA1, LED PA5, UART2 PA2/3 115200 8N1, SPI1 PB3/4/5 CS PA8. Модель NOR та fixture у sim/ мають ті самі source/binary hashes в обох роботах. TIM3 1 МГц, ті самі GPIO probes, -Os, однакова політика телеметрії. Окремо записати накладні витрати instrumentation та RTOS ticks/ISR. Використати source hash і ELF hash, а не тільки незмінний Git HEAD.

## Запуск

Перед GUI потрібен персональний допуск до робочого столу. Відкрити лише цей репозиторій. `make build`, `make -C sim`, Wokwi Start. Перевірити банер `storage=SPI_NOR ready=1` та IMU/ADC. Не змінювати MCU або ліцензію.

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

Для однієї метрики звірити STAT IMU interval jitter з міжфронтовими періодами IMU_MARK у VCD на спільному вікні. STAT imu execution включає pose/game, ширина IMU_MARK лише driver read, тому ці execution times різні за визначенням. Квантування TIM3 1 мкс і VCD nanosecond timestamps не означають nanosecond точність реального МК.

## Метрики та гіпотези

Фактична компіляційна пам'ять і frame information у metrics/, остаточні S1/S2/S3 до запусків відсутні. Порівнювати min/avg/max, jitter min/max, missed і deadline_misses, reaction min/avg/max/p99 з ≥30 подій, command receive-to-handler та окремо receive-to-wire, useful active fraction, polling CPU, watermark stack, heap_peak. Максимум S3 зіставляти з FR, середнє не є критерієм прийняття.

Реєстр гіпотез у limitations.md. RTOS має перевірити preemption на реальних блокувальних I²C/SPI викликах; збільшення throughput UART або фізичної flash capacity не очікується. Роздільні стеки потребують RAM, якої тут 12 КиБ. Окремо повторити простоту відновлення, незмінність правил hold і повний час startup, щоб виміряти ціну переходу.
