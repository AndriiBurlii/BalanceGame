# Поточні результати ЛР3

Source ID `7ab4072c57a8`; виміряний ELF SHA-256 `4bb2abefc34fb5890a118ee75c20dbf7a86778fa4826a08a38efafbfad292ba1`, HEX SHA-256 `07ff34ba4a621a03cde50f5f46b6598f5bdc9c09444df0d032594a7fc6366ad9`. Чиста ARM-збірка відтворила ELF/HEX/BIN побайтно. Вхідні UART, session, VCD та перевірені хеші зберігаються як первинні дані; [компактні результати](current-lab3/) не заміняють їх.

- S1: VCD 63,337 с і 3167 IMU-фронтів, 19,250–20,740 мс; IMU missed=0; game missed=6536 і deadline_misses=3166. Заплановані 90 с не досягнуто.
- S2: 3634000 мс за UART MCU, без виявленого reset; 121 результат і 121 VCD STORE; snapshot IMU 180350, missed=0, game missed=355454 і deadline_misses=180823. VCD 4075084,665 мс без регресу міток. Модель SPI NOR, не фізична flash.
- S3: 35 повних export з очікуваною кількістю рядків, 44 dropped рядки, 2 timeout IMU/2 recovery; 198 фронтів кнопки, 197 пар, 93 під час export, 1 непарний фронт; p99 38,684 мс і max 39,398 мс з debounce. CRC діагностики збігся з незалежним прикладом zlib, але фактичні SPI bytes незалежно не декодовано.

Host ASan/UBSan пройшли; coverage переносних App/Devices/TX: 307/308 рядків, 282/326 гілок; HAL і board не входять. ARM flash 31660/32768 B, RAM 9072/12288 B з резервами. Stack watermark S1 1144 B, S3 1200 B; heap peak=0 у цих snapshot. TIM3-статистика часу розійшлася з GPIO, тому WCET, jitter та корисне CPU не підтверджено; 100% polling не є useful CPU. Нові перевірки на фізичній платі, power cut та незалежне читання SPI на цьому ELF не виконані.

Сценарії та вимоги до повторення: [baseline ЛР4](../baseline-lab4.md).
