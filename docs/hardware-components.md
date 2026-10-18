# Компоненти BalanceGame

Бурлій Андрій Євгенійович, ІО-32. Поточний стенд форми B одночасно використовує I²C, ADC і GPIO.

| Компонент | Призначення та параметри | Первинне джерело |
|---|---|---|
| STM32C031C6 | Cortex-M0+, 48 МГц, 32 КіБ flash, 12 КіБ RAM; HAL | [DS13867, с.1, 31–36](https://www.st.com/resource/en/datasheet/stm32c031c6.pdf#page=1) |
| MPU6050 | Статичний roll для цілей і baseline. VDD 2,375..3,46 В, accel+gyro типово 3,8 мА; I²C до 400 кГц | [TDK PS-MPU-6000A-00 Rev3.4, с.10,14](https://invensense.tdk.com/wp-content/uploads/2015/02/MPU-6000-Datasheet1.pdf#page=14) |
| Регістри MPU | WHO_AM_I 0x75, PWR_MGMT_1 0x6B, CONFIG 0x1A, GYRO_CONFIG 0x1B, ACCEL_CONFIG 0x1C, ACCEL_XOUT_H 0x3B | [TDK register map Rev4.2, с.12–15,29–32,40](https://invensense.tdk.com/wp-content/uploads/2015/02/MPU-6000-Register-Map1.pdf) |
| Потенціометр 10 кОм | Ручний допуск 2..10°, подільник між 3V3 і GND, SIG → PA0. Струм 0,33 мА за 3,3 В | [Wokwi, pin names/controls](https://docs.wokwi.com/parts/wokwi-potentiometer) |
| Кнопка | Одне start/abort, PA1 pulldown, HIGH=pressed, debounce 30 мс. Замкнуті контакти 1.l/1.r та 2.l/2.r | [Wokwi, pin names/bouncing](https://docs.wokwi.com/parts/wokwi-pushbutton) |
| UART і LED | 115200 8N1, PA2/PA3; PA5 HIGH лише під час hold, діагностичний bringup окремо | [Wokwi Nucleo](https://docs.wokwi.com/parts/board-st-nucleo-c031c6) |

MPU масштабування ±2g: 16384 LSB/g; gyro ±250°/с: 131 LSB/(°/с); T=raw/340+36,53°C. 14 байтів об'єднуються big-endian зі знаком. Драйвер не повертає частково оновлені дані після помилки шини. ID не є калібровкою фізичної точності.

Для моделі потенціометра та кнопки немає конкретного придбаного виробу. Не приписуємо їм datasheet стороннього аналога чи виміряний peak. Формули подільника та замикання контактів перевіряють функцію моделі. До фізичного перенесення слід вибрати документовані деталі, перевірити контактний струм, опір і ADC source impedance. Рекомендація застосовувати pull/input і 0..VREF випливає з DS/RM STM32. Симуляція не вимірює шум, дребезг реального виробу або механіку.

[Pinout](pinout.md) містить адреси, живлення, роз'єми, частоти й відхилені варіанти. Гіроскоп зчитується для діагностики, інтегрування для кута не використовується. Альтернативи: енкодер прибирає ADC, контакт нахилу не дає signed roll, дисплей збільшує обсяг без зміни правил гри.

