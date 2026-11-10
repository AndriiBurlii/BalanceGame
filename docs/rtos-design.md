# BalanceGame: організація на FreeRTOS

Кандидат реалізації; не твердження про успішний запуск. Результати збірок і виконання визначають статус у локальному Lab04/Work/checklist.json.

Ядро FreeRTOS V11.1.0, офіційні джерела і SHA-256 архіву в `firmware/Middlewares/FreeRTOS/VERSION.json`. Порт GCC/ARM_CM0 (Cortex-M0+), MPU вимкнено. ARM_CM4F і DWT CYCCNT для STM32C031C6 непридатні. Збережено частоту 48 МГц і периферію ЛР3.

| Задача | Пріоритет | Стек, слова / байти | Очікування | Власність |
|---|---:|---:|---|---|
| control | 3 | 384 / 1536 | notification PA1 або один tick; під час async I2C просуває bounded state machine | Game, calibration, ADC difficulty, UART parser, RAM history, telemetry |
| journal_tx | 1 | 256 / 1024 | xTaskDelayUntil, один tick | кроки NOR та порційний export/STAT |
| IDLE | 0 | 96 / 384 | створюється ядром | runtime accounting, без WFI згідно з відомою межею симулятора |

Дві робочі задачі обрано через 12 КіБ RAM: окремі стеки для кожного дрібного кроку коштували б більше за корисну ізоляцію. Найвищий пріоритет має єдиний власник гри: debounce/hold/deadline і команди не конкурують за Game mutex. ADC та асинхронна I2C машина зберігають фазу старого розкладу, прострочені релізи пропускаються з лічильниками. Під час короткого асинхронного I2C обміну control не засинає на цілий tick, щоб 100 Гц не перетворювали шість етапів обміну на штучний timeout. Це свідома ціна в CPU, яку належить виміряти.

ISR PA1 зберігає timestamp, передає task notification через FromISR і запитує PendSV. Debounce залишається в control: пробудження від фронту саме по собі ще не є підтвердженим натисканням. ISR I2C лише приймає байти, USART зберігає попередні кільцеві RX/TX. На M0+ критичні секції порту використовують PRIMASK, а не недоступний BASEPRI; усі API з ISR тільки FromISR.

ScoreStore має попередню чергу 4 результатів, CRC32 і окремий commit; mutex з priority inheritance захищає submit/step, перевірку перед start, діагностичний read і recover. SPI1 і I2C1 фізично різні шини; спільний bus mutex між ними штучно не додається. Низькопріоритетний export читає один незмінний snapshot, доки control не побачить завершення. Швидкість UART 115200 не змінена.

HAL SysTick збережено 1 кГц: він лишається джерелом t_ms і субмілісекундної інтерполяції. При kernel tick 100 Гц лише кожне десяте переривання викликає ядро. Це дає однаковий timestamp-метод для двох kernel rates; у вартості окремо рахуються HAL interrupt і виклики kernel tick. Значення run-time stats є інтервалами планування і включають ISR, що перервав задачу; вони не є чистим WCET. За одну годину 32-bit us counter не переповнюється (межа близько 71,6 хв); довші вікна потребують розширення. Старий active_permille збережено для сумісності, його не видають за корисне CPU.

`tasks` додає TASK runtime/high-water marks, OS tick/switch/ISR-task counters, heap current/min і MSP watermark. Попередні команди й формат рядків лишаються. Snapshot статистики і вивід не слід включати у часовий інтервал навантаження. Власні task stacks входять у heap_4, тому heap reservation не можна додавати до них вдруге.

LTO лишається для прикладного C; port.c/portasm.c збираються без LTO, бо ARMv6-M naked assembly під міжмодульною оптимізацією отримав недопустимі branch/literal offsets. Власний SysTick wrapper потребує окремого імені kernel handler. Для capacity3 застосовано C-only startup без CRT constructor/exit registration та обмежено одноразове inlining; оригінальний startup ЛР3 збережено.

ЛР3 відтворюється з frozen source archive в Lab04/Work, не з нинішніх production-файлів. Збережений lab3 tag не пересувається в цьому запуску. Поточні runtime зміни ще потребують перевірки на МК; ARM build і host tests не є доказом роботи планувальника, датчиків або persistence.
