# Архітектура BalanceGame

Один власник стану гри в super loop. ISR UART переносить байти, прикладні модулі не знають про HAL. Точні правила й межі наведено у [PRD](PRD.md).

```mermaid
flowchart LR
  GPIO[Кнопка PA1] --> Board[Platform / board]
  ADC[Потенціометр PA0] --> Board
  MPU[MPU6050 PB8/PB9] --> Board
  Board --> Driver[Devices / mpu6050]
  Driver --> Run[Platform / runtime]
  Run --> Pose[App / pose]
  Pose --> Game[App / game]
  Game --> Hist[App / history]
  Run --> UI[UART та LED]
```

| Модуль | Відповідальність |
|---|---|
| Core, Drivers | Ініціалізація STM32C031C6, HAL/CMSIS, IRQ |
| Platform / board | Обмежені транзакції I²C, ADC з PA4, черги UART, кнопка, LED |
| Devices / mpu6050 | ID, конфігурація ±2g/±250°/с, 14 байтів даних, статус шини |
| App / pose | roll atan2(ay,az), норма, 50 послідовних точок еталона |
| App / game | countdown, номер раунду, hold, дедлайн, чотири результати |
| App / history | 32 результати RAM, лічильник overwrite, snapshot |
| Platform / runtime | Розклад, debounce, команди, порційний export |

Стани: uncalibrated → calibrating → ready → countdown → round → result. Fault анулює готовність; вихід потребує успішної перевірки IMU та калібрування. Кнопка з ready/result починає гру, з countdown/round перериває; калібрування запитується UART. Невдале калібрування залишає числовий старий baseline для діагностики, але не дозвіл start.

Час є uint32 мс SysTick. Різниці unsigned коректні при wrap для інтервалів менше 2^31 мс. Кожна гра має 2 с countdown, до 20 с на раунд і hold 3 с. Round deadline обробляється після нового sample: точний дедлайн допускає успіх; пізніший sample ні. Повтор тієї самої часової мітки не є новими даними. Після розриву понад 40 мс hold починається заново; понад 100 мс без придатного вектора гра invalid. Один sample не може завершити два раунди.

Періоди: IMU 20 мс, ADC 50 мс, кнопка кожне poll, UART status 200 мс. Export копіює RAM snapshot один раз, передає не більше одного запису за poll, лише за наявності місця в TX. Немає HAL_Delay для навантаження. RX має обмежений бюджет, переповнений рядок відкидається цілком.

## Пам'ять і продовження

32 GameResult та 32 елементи snapshot, обмежені RX/TX. Динамічне виділення в прикладному коді відсутнє. Фактичні size/map та ресурси додаються після збірки. STM32C031C6 має 32 КіБ flash і 12 КіБ RAM. Резерв стеків FreeRTOS треба оцінити окремо.

STORE-01: FR-15 відкладено до ЛР3. RAM та UART export не є постійним носієм. Кандидат W25Qxx через SPI1 PB3/PB4/PB5 і CS PA8 потребує розширення схеми, перевірки erase/program/read/reset і часткового запису. Формат має містити sequence/version/CRC/commit marker. Незавершений запис не повинен створити won. У ЛР2 ці операції не заявляються.

Для ЛР3 кандидат TIM3 як мікросекундний лічильник із розширенням переповнення та GPIO PB0/PB1. У ЛР2 рішення гри використовує лише мс SysTick. DWT Cortex-M4 не переноситься на M0+. Модель таймера ще треба перевірити; не заявляється готовим вимірювачем CPU. У ЛР4 можливі задачі збору, гри й UI з єдиним власником Game; час у повідомленні не замінює перевірку свіжості. Вимоги ЛР5–6 невідомі.

Спільні HAL/CMSIS і генератор походять із дозволеного SP-Boilerplate та [stm32-hello-wokwi](https://github.com/wokwi/stm32-hello-wokwi). Стара багатопрофільна охоронна логіка не є частиною BalanceGame.

