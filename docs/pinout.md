# Підключення BalanceGame

Nucleo-C031C6, STM32C031C6 LQFP48. Монтажна схема: diagram.json, усі GND спільні.

| MCU | AF/блок | Nucleo | Пристрій | Рівень та причина |
|---|---|---|---|---|
| PB8 | AF6 I2C1 SCL | D15 CN5.10 / CN10.3 | MPU SCL, D0 аналізатора | 3,3 В, 4,7 кОм до 3V3, штатна шина |
| PB9 | AF6 I2C1 SDA | D14 CN5.9 / CN10.5 | MPU SDA, D1 | 3,3 В, 4,7 кОм, та сама I2C1 |
| PA0 | ADC1 IN0 | A0 CN8.1 / CN7.28 | Потенціометр SIG | 0..3,3 В, analog без pull |
| PA1 | GPIO input | A1 CN8.2 / CN7.30 | Кнопка до 3V3, D3 | Внутрішній pulldown, HIGH натиснуто |
| PA2 | AF1 USART2 TX | VCP / CN7.37 | Monitor RX, D2 | 115200 8N1, 3,3 В |
| PA3 | AF1 USART2 RX | VCP / CN10.10 | Monitor TX, D6 | Окремий RX, не Arduino D0 |
| PA4 | GPIO output | A2 CN8.3 / CN7.32 | ADC_MARK, D4 | Start/Poll/Get/Stop, не аналоговий сигнал |
| PA5 | GPIO output | D13 CN5.6 / CN10.11 | HOLD LED, D5 | HIGH під час hold |
| PB0 | GPIO output | A3 CN8.4 / CN7.34 | IMU_MARK, D7 | Огортає читання IMU |
| 3V3/GND | Power | CN6.4/CN6.6 | MPU VCC/GND; pot VCC/GND | MPU AD0 до GND |

Джерела: [DS13867, pin definitions і AF, с.31–36](https://www.st.com/resource/en/datasheet/stm32c031c6.pdf#page=31), [UM2953, рис.7 і табл.11, с.19–20](https://www.st.com/resource/en/user_manual/um2953-stm32c0-nucleo64-board-mb1717-stmicroelectronics.pdf#page=19). У табл.12 UM2953 Rev1 SCL/SDA переставлено; схема дотримується DS та табл.11. VCP §6.9. PA13/14 лишаються SWD.

MPU: 7-бітна адреса 0x68 за AD0=0; wire 0xD0/0xD1. WHO_AM_I 0x75 → 0x68. Init: 0x6B=01, 0x19=09, 0x1A=03, 0x1B=00, 0x1C=00. ±2g, ±250°/с, DLPF3, внутрішній темп 100 Гц. Read 14 байтів з 0x3B кожні 20 мс. Кнопка й потенціометр не мають chip ID.

HSI48 → HCLK/PCLK 48 МГц. TIMINGR 0x20303E5D: PRESC2, SCLDEL3, SDADEL0, SCLH62, SCLL93. Програмована сума high/low (63+94)·3/48МГц=9,8125 мкс, до врахування фільтрів/фронтів. Ціль 100 кГц, вимірюється новим VCD. UART 115200, біт 8,681 мкс. ADC PCLK/2=24 МГц; sampling160,5 + conversion12,5 =7,21 мкс теоретично. PA4 включає накладні витрати. ADC кожні 50 мс.

Проєктний бюджет периферії: MPU 5 мА, pot 10 кОм 0,33 мА, натиснута кнопка з внутрішнім pull 0,1 мА резерв, LED 5 мА резерв, I²C pull-ups до 1,4 мА разом. Округлено 15 мА. Це резерв, не виміряний peak. За резерву плати 100 мА та обмеження 500 мА 3V3 з UM2953 §6.5.2 залишається 385 мА. Реальний струм плати, модуль MPU й фронти треба виміряти на залізі. t_r≈0,8473·4,7кОм·100пФ≈0,40 мкс є розрахунком для припущеної ємності, не виміром Wokwi.

Відхилено: PA0 одночасно для кнопки й pot, бо analog/GPIO конфліктують; PA5 як SPI SCK, бо зайнятий LED; D0/D1 з USART2, бо ці позначення належать USART1. Для ЛР3 зарезервовано SPI1 AF0 PB3/PB4/PB5, CS PA8, probe PB1 і TIM3. Вони не ввімкнені й flash ще відсутня. Це мінімізує зміну поточних проводів, але не підтверджує майбутню модель носія.

