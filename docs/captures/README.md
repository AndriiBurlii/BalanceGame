# Власна перевірка BalanceGame у Wokwi

27.10.2026 повторний запуск на чинній ліцензії пройшов, trial не активовано. Перевірено ту саму HAL-прошивку `b6c4ee31f69a`, джерела й ELF/HEX/BIN не змінювалися. Це цифрова модель STM32C031C6, не фізичний стенд. Попередня помилка expired license збережена в історії перевірки.

![Три компоненти власного стенда](screenshots/wokwi-board.png)

| Запис | Фактичний результат |
|---|---|
| [run1](raw/run1.vcd.gz), [UART](raw/run1-uart.log) | Boot self-test, probe 0x68, калібровка 50 точок, bringup, lost після двох цілей, export |
| [run2](raw/run2.vcd.gz), [UART](raw/run2-uart.log) | Після повернення Y до 0 g: калібровка; цілі 0°, +14,036°, −14,036°; won, completed=3; export |
| [run3](raw/run3.vcd.gz), [UART](raw/run3-uart.log) | NACK 0x69 і повернення 0x68; відхилення калібровки при −14°; ADC 0/2050/4095; start і aborted кнопкою; допуск 10° збережено після зміни ADC на 0 |
| [run4](raw/run4.vcd.gz), [UART](raw/run4-uart.log) | Після reset history=0; NACK під час countdown дав invalid; start відхилено до нової калібровки; надто довгу команду відхилено |

Контроли змінювались через власне вікно VS Code, UART записувався через RFC2217 localhost:4504, 115200 8N1. У run2 Y спочатку зберігся з попередньої симуляції, тому перед калібровкою його повернуто до 0. Нотатки `*.events.jsonl` записані після GUI-дій; їхній wall time не є точним часом фронту. Час сигналів міститься у VCD. UART run1 має 26 початкових рядків до reset; аналіз цього запуску починається з наступного банера BalanceGame. Перший запис починає події на 46,88635 мс і не задає всіх початкових рівнів; цей інтервал не використано для висновків про boot-обмін I²C.

[provenance.json](provenance.json) містить SHA256 оригінальних VCD та gzip, прошивки й часові вікна. Розпаковані VCD побайтово збігаються з власними експортами. Аналізатор: D0=SCL PB8, D1=SDA PB9, D2=UART TX PA2, D3=BUTTON PA1, D4=ADC_MARK PA4, D5=HOLD_LED PA5, D6=UART RX PA3, D7=IMU_MARK PB0; trigger off, bufferSize=4000000. У кожному файлі менш як 4 млн змін рівнів.

## Розбір I²C

![Власний WHO_AM_I у PulseView](screenshots/pulseview-whoami.png)

У [whoami.sr](windows/whoami.sr) видно START, далі `1101000` як адресу 0x68 та W=0, разом 0xD0. На дев'ятому SCL SDA=0, slave ACK. Наступні біти `01110101` є 0x75, також ACK. Адаптер завершує write через STOP і починає окремий START для read, а не repeated START. Read-адреса 0xD1 має ACK, дані `01101000` дають 0x68. Останній NACK виставляє master перед STOP; це нормальне завершення читання. [Декод sigrok](windows/whoami.decode.txt).

![Власний адресний NACK у PulseView](screenshots/pulseview-nack.png)

У [address-nack.sr](windows/address-nack.sr) `11010010` означає адресу 0x69 та W=0. Дев'ятий біт SDA=1 є slave NACK. Це відрізняється від master NACK останнього байта нормального read. Після STOP є ще START під час скидання адаптера в моделі; його видно у [декоді](windows/address-nack.decode.txt), він не видалений. UART повернув bus=1, повернення адреси 0x68 та калібровка відновили готовність. Тест не моделює фізичний SDA-stuck.

![14 байтів власного burst](screenshots/pulseview-burst.png)

У [burst-positive.sr](windows/burst-positive.sr) 14 байтів із 0x3B: `00 00 10 00 40 00 EF 5C 00 00 00 00 00 00`. AX=0, AY=4096, AZ=16384 LSB, тобто (0,250,1000) mg. Температура драйвера 24001 m°C, gyro=(0,0,0), roll=14036 mdeg. [captured-vector.json](captured-vector.json) прив'язує байти до run2 та ns 32570618075; [fixture](../../tests/fixtures/wokwi_mpu6050.h) перевіряється через mpu6050_read і pose_roll у test_driver. Синтетичні граничні сценарії збережено окремо.

## Часові вимірювання

![Маркери ADC та IMU у PulseView](screenshots/pulseview-adc.png)

Час виміряно з первинних подій VCD: [measurements.json](measurements.json), [повторний аналіз run3](run3-check.jsonl).

| Параметр | Фактичне значення та межа висновку |
|---|---|
| SCL у стабільному burst | Період близько 10,000 мкс, 100 кГц; при boot можливі окремі короткі фронти |
| UART TX | Однобітні інтервали 8,675–8,700 мкс, налаштування 115200 8N1 |
| ADC, run3 | min/median/max періоду 49,016/50,003/54,797 мс; ширина включає HAL, не лише перетворення |
| IMU, справний run2 | Період 18,876/19,998/24,034 мс; типовий маркер 2,030 мс. Під час fault опитування припиняється до recovery |
| BUTTON → перший байт повідомлення | 29,829 та 30,228 мс від останнього фронту брязкоту; включає квантування tick, polling і UART-чергу. Це не окремий GPIO-маркер внутрішнього рішення |
| STATUS RX stop → HISTORY TX start, run3 | 21,225–32,475 мс, 3 запити, включно з export; спостережені приклади, не доведений worst case |
| HOLD_LED, run2, три раунди | 2999,893 / 2999,960 / 3002,555 мс; початковий boot-імпульс 5,607 мс до них не належить |
| Bringup, run1 | tick t_ms=31051/32051/33051/34051. PA5 високий близько 1 с між tick2 і tick3; після tick4 runtime одразу гасить LED |

VCD має одиницю 1 нс і подієвий запис, це не частота вибірки 1 ГГц. [Вікна](windows/) зсунуті до нуля зі збереженням різниць часу; їхній origin наведено у provenance.json. SR для I²C/UART/ADC/кнопки імпортовано при 20 МГц, квантування до 50 нс; для повільного LED при 1 МГц, до 1 мкс. Невідомі початкові значення залишені x у похідному VCD. Частковий перший UART-рядок button-вікна не використано; точні байти декодера є в [button-uart.bin](windows/button-uart.bin), повні рядки в [button-uart.txt](windows/button-uart.txt).

Відтворення з кореня репозиторію:

```sh
python3 tools/analyze_capture.py docs/captures/raw/run3.vcd.gz
sigrok-cli -i docs/captures/windows/whoami.vcd -I vcd:downsample=50:skip=0 -o /tmp/balancegame-whoami.sr -O srzip
sigrok-cli -i /tmp/balancegame-whoami.sr -P i2c:scl=SCL:sda=SDA -A i2c=addr-data --protocol-decoder-samplenum
pulseview -D -c -i docs/captures/windows/whoami.sr -s docs/captures/windows/whoami.pvs
```

У PulseView натиснути Zoom to Fit. PVS походить із власної збереженої сесії. Знімки є суцільними обрізаними фрагментами власних вікон; [хеші й межі обрізання](screenshots/provenance.json) збережено.

Точні 2980/3000 мс, 20000/20020 мс, wraparound, 40/32 записи й усі переповнення RX перевіряються host-тестами. Фізичний стенд, електричні фронти/струм, SDA-stuck, SPI/flash, довгий worst-case прогін і відео 2–3 хв із голосом студента цими записами не підтверджені. Відео не додано до Git. Повну готовність до здачі не заявлено.
