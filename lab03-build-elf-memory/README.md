# Lab 03 — Build, ELF та організація пам'яті

## Середовище і відхилення від методички

Лабораторна написана для Linux (ELF). Тут виконано на **macOS на Apple Silicon (arm64)**, де:

- `gcc` — це Apple clang; формат виконуваних файлів — **Mach-O**, а не ELF;
- ISA — **AArch64 (arm64)**, а не x86-64; прапорець `-masm=intel` ігнорується (clang попереджає `argument unused`);
- команди замінено аналогами:

| Методичка (Linux) | Тут (macOS) |
|---|---|
| `readelf -h` | `otool -hv`, `file` |
| `readelf -S`, `objdump -s -j` | `otool -l`, `size -m`, `otool -s` |
| `ldd` | `otool -L` |
| `ps -p`, `/proc` | `ps -p`, `vmmap` |
| `nm`, `objdump -d`, `size`, `file` | ті самі |

Назви секцій відрізняються: `.text` → `__TEXT,__text`; `.rodata` → `__TEXT,__const` / `__TEXT,__cstring`; `.data` → `__DATA,__data`; `.bss` → `__DATA,__bss` та `__DATA,__common`. Висновки про ідеї (етапи збірки, секції, стек/heap) від цього не залежать, але конкретні адреси, імена та розміри — від macOS. Усе відтворюється командами нижче; артефакти лежать у `build/` (не в git).

```bash
mkdir -p build && cd build && gcc -Wall -Wextra ../program.c -o program && ./program   # Result: 30
```

## 1–5. Build pipeline (`program.c`)

```bash
gcc -E program.c -o program.i
gcc -S -O0 program.i -o program.s
gcc -c program.s -o program.o
gcc program.o -o program
```

| Файл | Етап | Що містить | CPU виконує безпосередньо? |
|---|---|---|---|
| `.c` | source | C-код, написаний людиною (18 рядків) | ні |
| `.i` | preprocessor | C-код з розкритими `#include`/макросами (584 рядки; `file`: ASCII text) | ні |
| `.s` | compiler | Assembly як текст (`file`: assembler source text); є `_add:`, `_main:` | ні |
| `.o` | assembler | бінарний Mach-O object arm64: machine code + таблиця symbols, адреси ще не остаточні | ні (не злінковано) |
| executable | linker | Mach-O 64-bit executable arm64: код, дані, залежності від dylib | так (після завантаження ОС) |

- **Чому `.i` більший за `.c`?** Директива `#include <stdio.h>` замінена всім вмістом заголовка (оголошення типів і функцій); 18 → 584 рядки. `main` знаходиться у рядку 577.
- `.i` — все ще C, не machine code, CPU його виконати не може. `.s` — текст, не machine code; `.o` — бінарний (першими байтами `cf fa ed fe` — magic Mach-O), тому `cat program.o` виглядає як сміття.
- `objdump -d program.o` дизасемблює байти з `.o` назад у Assembly (напр. `0b090100 add w0, w8, w9` для `a + b`).

### Symbols (`nm program.o`)

```
0000000000000000 T _add            # визначено тут (код)
0000000000000020 T _main           # визначено тут (код)
0000000000000074 D _global_value   # визначено тут (ініціалізовані дані)
0000000000000004 C _global_empty   # common / неініціалізовані дані
                 U _printf         # undefined: реалізація поза файлом
```

`program.o` містить реалізацію `add()` і `main()`, але **не `printf()`** (`U` = undefined). Щоб програма могла викликати `printf`, linker під час збірки знаходить його в системній бібліотеці та зв'язує виклик.

## 6. Linker error

```
$ gcc -c main.c -o main.o        # OK
$ gcc main.o -o app
Undefined symbols for architecture arm64:
  "_calculate", referenced from:
      _main in main.o
ld: symbol(s) not found for architecture arm64
```

Компіляція `main.c` проходить, бо оголошення `int calculate(int, int);` достатньо компілятору: він знає сигнатуру й залишає в `.o` посилання `U _calculate`. Лінкер же мусить знайти **реалізацію**, а її немає в жодному об'єктному файлі чи бібліотеці.

Виправлення: `gcc -c calculate.c -o calculate.o` (`nm calculate.o` → `T _calculate`), потім `gcc main.o calculate.o -o app && ./app` → `30`.

## 7. Формат виконуваного файлу

`file program` → `Mach-O 64-bit executable arm64`. `otool -hv program`:

| Властивість (аналог ELF) | Значення |
|---|---|
| Class (розрядність) | 64-bit (`MH_MAGIC_64`) |
| Data (endianness) | little-endian (arm64; `cf fa ed fe` на початку) |
| Type | `EXECUTE` (PIE: `DYLDLINK TWOLEVEL PIE`) |
| Machine | `ARM64` |
| Entry point | задається load-командою `LC_MAIN` (не поле заголовка, як в ELF) |

`ELF64` означало б 64-бітний ELF; `Machine` показує ISA (x86-64 / AArch64). Тут — не ELF, а Mach-O arm64.

## 8–9. Секції (`otool -l`, `size -m`)

Секції `program` та `sections`:

| Секція (ELF-аналог) | Що містить у наших програмах |
|---|---|
| `__TEXT,__text` (.text) | код функцій `add`, `main` |
| `__TEXT,__cstring` / `__const` (.rodata) | рядкові літерали `"Result: %d\n"`; `const char message[]` (`__const`) |
| `__DATA,__data` (.data) | ініціалізовані змінні: `global_value = 10`; `initialized`, `static_initialized` (`0x7b`, `0x1c8` = 123, 456) |
| `__DATA,__bss` / `__common` (.bss) | неініціалізовані: `global_empty`, `uninitialized`, `static_uninitialized` (zero-fill, місце у файлі не займають) |

`sections.c` (`nm`): `D _initialized`, `d _static_initialized` (`__data`), `b _static_uninitialized` (`__bss`), `S _uninitialized` (`__common`, zero-fill), `S _message` (`__const`, read-only). `otool -s` підтверджує: у `__data` лежать байти `7b 00 00 00 c8 01 00 00`, а `message` у `__const` — `"Computer Systems"`.

## 10. Велика `.bss`

| | `__text` | `__const`+`__cstring` | `__data` | zero-fill (`__bss`+`__common`) | розмір файла |
|---|---|---|---|---|---|
| `int uninitialized;` | 132 | 17+16 | 8 | 4 + 4 | 50 152 B |
| `int large_array[100000];` | 132 | 17+16 | 8 | 4 + **400 000** | 50 160 B |

`__common` зріс з 4 до 400 000 байтів, а файл — лише на 8 байтів. Zero-fill секція описується в заголовку (адреса і розмір), але її нулі **у файлі не зберігаються**: завантажувач просто виділяє пам'ять і заповнює нулями під час запуску. Тому `.bss` збільшує обсяг пам'яті процесу, а не розмір executable. (Сам файл ~50 KB, бо в macOS-виконуваних є вирівнювання на 16 KB сторінки, load-команди та code signature.)

## 11. Динамічні бібліотеки

`otool -L program` (аналог `ldd`):

```
/usr/lib/libSystem.B.dylib (compatibility version 1.0.0, current version 1359.40.3)
```

- Реалізація `printf()` не лежить в executable: там лише stub-виклик (`__stubs`, `__got`), а код — у `libSystem` (`.dylib` — аналог Linux `.so`, shared library).
- Кілька процесів використовують одну копію бібліотеки в пам'яті (сторінки з її кодом спільні), тому економиться RAM і диск; крім того, бібліотеку можна оновити без перезбирання програм.

## 12. Executable vs process

`./process` друкує `PID: 30291`; у другому терміналі `ps -p 30291 -o pid,ppid,stat,etime,command`:

```
  PID  PPID STAT ELAPSED COMMAND
30291 30287 SN     00:01 ./process
```

`vmmap 30291` показує реальну карту пам'яті процесу: `__TEXT`, `__DATA_CONST` самої програми, стек (stack guard), `libobjc`, `libdyld` тощо. Executable — це **файл** на диску (пасивний набір байтів); process — це **виконання** цієї програми в ОС: має PID, власний address space, стан, стек і heap. З одного файла можна запустити багато процесів.

## 13–14. Де знаходяться дані

Прогноз (до запуску):

| Об'єкт | Очікувана область |
|---|---|
| `main` | code |
| `global_initialized` | data |
| `global_uninitialized` | bss |
| `static_initialized` | data |
| `static_uninitialized` | bss |
| `local` | stack |
| dynamic allocation | heap |

Результат (`./memory`, один із запусків):

```
Function main:         0x1025d0598   # __text      (code)
Global initialized:    0x1025d8000   # __data
Static initialized:    0x1025d8004   # __data
Static uninitialized:  0x1025d8008   # __bss
Global uninitialized:  0x1025d800c   # __common    (bss)
Dynamic allocation:    0x102e211e0   # heap
Local variable:        0x16d82e678   # stack
```

Прогноз підтвердився, з уточненням: на macOS неініціалізована глобальна змінна потрапляє в `__common` (різновид zero-fill), а не в `__bss`.

- Поруч одна з одною: всі глобальні/статичні змінні (`0x...8000`–`0x...800c`, одна сторінка); код (`0x...0598`) лежить нижче, окремо.
- `global_initialized` і `global_uninitialized` — в одній області даних (різниця 12 байтів), але в різних секціях.
- `local` (`0x16d8...`) далеко від глобальних змінних і від heap — стек у зовсім іншій частині address space.
- Адреса `malloc` (`0x102e2...`) недалеко від image програми, але в іншому регіоні, ніж стек.
- Адресний простір поділений на області: image програми (код, потім дані) → heap → ... → stack на великих адресах.

**Чи однакові адреси між запусками?** Ні (три запуски): `main` = `0x1025d0598`, `0x1004e0598`, `0x104c4c598`; `local` = `0x16d82e678`, `0x16f91e678`, `0x16b1b2678`. Зсуваються база image, heap і стек — це **ASLR**; зміщення всередині image (`...0598`, `...8000`) і молодші біти стека лишаються незмінними.

## 15. Stack (`stack.c`)

```
level1: &a = 0x16b53a66c
level2: &b = 0x16b53a64c
level3: &c = 0x16b53a62c
```

Кожен вкладений виклик має меншу адресу (на 0x20 = 32 байти менше): стек росте **вниз**, до менших адрес; кожен виклик створює свій stack frame. Це збігається з моделлю x86-64 і з arm64 у цьому середовищі, але універсальним правилом для всіх ISA/ABI це не є.

## 16. Heap (`heap.c`)

Прогноз: адреси не гарантовано послідовні. Результат:

```
a: 0x1030091e0
b: 0x1030091f0
c: 0x103009200
```

Тут адреси йдуть послідовно з кроком 16 байтів (мінімальний блок allocator-а), але це особливість поточного allocator-а, а не гарантія `malloc`. Головне: heap-адреси (`0x1030...`) — в іншому регіоні, ніж стек (`0x16b...`).

## 17. `memory_map.c`

```
Code/function:           0x102dd4598
Global initialized:      0x102ddc000
Static initialized:      0x102ddc004
String literal:          0x102dd47ec
Static uninitialized:    0x102ddc010
Global uninitialized:    0x102ddc014
Heap allocation:         0x1036e51e0
Stack/local:             0x16d02a678
```

Секції з `otool -l` (базова адреса image до ASLR `0x100000000`): `__text` `0x598`, `__cstring` `0x704`–`0x7fd` (там рядковий літерал `0x...47ec`), `__data` `0x8000`, `__bss` `0x8010`, `__common` `0x8014`.

```
Higher addresses

┌──────────────────────────────────────┐
│ Stack      0x16d02a678               │  local
├──────────────────────────────────────┤
│                 ...                  │
├──────────────────────────────────────┤
│ Heap       0x1036e51e0               │  malloc(sizeof(int))
├──────────────────────────────────────┤
│ .bss/.common 0x102ddc010-0x102ddc014 │  static_uninitialized, global_uninitialized
├──────────────────────────────────────┤
│ .data      0x102ddc000-0x102ddc004   │  global_initialized, static_initialized
├──────────────────────────────────────┤
│ .cstring   0x102dd47ec               │  літерал "Computer Systems"
├──────────────────────────────────────┤
│ .text      0x102dd4598               │  function(), main()
└──────────────────────────────────────┘

Lower addresses
```

(Адреси — з одного запуску; між запусками змінюються через ASLR.)

## Відповіді на контрольні питання

1. Preprocessor → compiler → assembler → linker → (loader при запуску).
2. Підставляє `#include`, розкриває макроси (`#define`), обробляє `#if` — повертає C-код.
3. Compiler створює Assembly для цільової ISA.
4. Assembler перетворює Assembly на machine code в object file.
5. Machine code, дані, таблицю symbols і relocations.
6. Linker об'єднує object-файли та бібліотеки, розв'язує посилання між symbols і створює executable.
7. Linker не знайшов реалізацію (визначення) symbol, на який є посилання.
8. Symbol — ім'я функції чи змінної в object-файлі/executable з адресою (або позначкою undefined).
9. Header — текстовий файл з оголошеннями для компілятора; library — скомпільований код з реалізаціями, який підключає linker.
10. ELF — формат виконуваних і об'єктних файлів у Linux (на macOS аналог — Mach-O).
11. `.text` — машинний код функцій.
12. `.rodata` — дані лише для читання: рядкові літерали, константи.
13. `.data` — ініціалізовані змінні (значення зберігаються у файлі); `.bss` — неініціалізовані/нульові (у файлі лише розмір).
14. Бо `.bss` не зберігається у файлі — завантажувач виділяє й обнуляє пам'ять під час запуску.
15. Список динамічних бібліотек, від яких залежить програма (на macOS — `otool -L`).
16. Executable — файл на диску; process — запущена програма з PID, адресним простором і ресурсами.
17. На стеку, у stack frame поточної функції.
18. Для динамічного виділення пам'яті, час життя якої не пов'язаний із викликом функції (`malloc`/`free`).
19. Stack — автоматичне, LIFO, швидке, кадри функцій, росте вниз; heap — вручну (`malloc/free`), довільний час життя, розмір обмежений ОС.
20. Через ASLR — ОС навмисно змінює базові адреси областей при кожному запуску (безпека).
21. Temporal locality — дані, до яких щойно зверталися, ймовірно знадобляться знову незабаром.
22. Spatial locality — після звернення до адреси ймовірні звернення до сусідніх адрес.

## Висновок

Експериментально пройдено весь шлях `.c → .i → .s → .o → executable`: `.i` — це C без директив, `.s` — текстовий Assembly, `.o` — бінарний код з невирішеними symbols (`U _printf`), а виконуваний файл утворюється після роботи linker-а. Linker error `undefined symbol` показав різницю між оголошенням і визначенням. Секції (`__text`, `__const/__cstring`, `__data`, `__bss/__common`) відповідають видам даних; велика zero-fill секція (400 000 байтів) практично не збільшила файл. У процесі код і дані image лежать разом, heap і stack — в окремих областях; стек росте вниз, а адреси змінюються при кожному запуску (ASLR). Усі результати отримані на macOS/arm64 (Mach-O), тому імена секцій, адреси й деякі розміри відрізняються від Linux/ELF/x86-64.
