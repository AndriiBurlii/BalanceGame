# Моделі стенда ЛР3

`bg-nor` є власною підмножиною команд W25Q32JV, не повною моделлю Winbond. JEDEC EF4016; 4 МіБ ініціалізуються FF. Реалізовано READ 03, RDSR 05, WREN 06, PP 02, SE 20, JEDEC 9F. Немає quad, status protection, JEDEC timing, endurance та retention. Піни PB3/4/5 AF0, CS PA8. Службовий PA7 моделює увімкнення живлення NOR; це не штатний pin W25Q.

Model PP має WIP 3 мс з 30 порціями, SE має WIP 45 мс з 45 порціями. Ці числа задано в моделі. Winbond наводить для JV typical/max PP 0,4/3 мс і SE 45/400 мс. Рівномірна часткова зміна bytes є fault-injection припущенням, фізичний torn erase не визначено. Вимір моделі не перевіряє datasheet. Джерело: [Winbond product brief 2026](https://www.winbond.com/productResource-files/Winbond%20W25Q-RV%20Series%20Flash%20Product%20Brief%202026.pdf).

Після MCU reset модель має зберегти cells, після stop/start усього симулятора cells повертаються до FF. Живлення PWR LOW скасовує WIP і залишає вже змінені bytes. Це дозволяє перевірити CRC/commit, але не BOR, напругу чи фізичну надійність носія. `cut body|commit|erase` діє через PA7 під час відповідної операції, `recover` повертає PA7 і повторно читає журнал. Без нового успішного старту NOR помилка не приховується.

`bg-buttons` є окремим генератором фізичного рівня PA1 з PA9 GATE. Він не викликає ігрові функції. Під час release вихід INPUT, тому ручна кнопка працює при rig off. Вбудований seed 0xBAB1A3 дає повторювану послідовність; фактичний час і кількість подій беруться з VCD/MCU, не з плану генератора.

Збірка моделей: `make -C sim`, образ `balancegame-lab3-chip-tools:local`, Dockerfile локально у Lab03/Work/chip-tools. Власний `chip-api.h` містить лише декларації ABI з [Wokwi Chips API](https://docs.wokwi.com/chips-api/), реалізації симулятора немає. `node tools/test_nor_model.mjs` виконує WASM під host-заглушками API; це не запуск Wokwi або MCU.
