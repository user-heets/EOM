# Lab 06 — Віртуальна пам'ять, file descriptors та I/O

## Середовище і відхилення від методички

macOS на Apple Silicon (arm64), Apple clang (`gcc`). Методичка розрахована на Linux, тому:

| Методичка | Тут | Статус |
|---|---|---|
| `/proc/PID/maps` | `vmmap -w PID` | замінено |
| `/proc/PID/status` (VmSize/VmRSS) | `ps -o vsz=,rss= -p PID` | замінено |
| `ls -l /proc/PID/fd` | `lsof -p PID` | замінено |
| `strace ...` | **не доступний** (`strace` немає, `dtruss` вимагає пароль `sudo`) | **не виконано** |

Для `strace`-розділів (invalid memory, I/O trace, buffering trace, `file_copy`) нижче — команди і **очікуваний** вигляд; реальний вивід не отримано. Поведінку `printf` vs `write` при цьому все одно видно в реальному виводі програм (через pipe). Усі C-програми скомпільовано з `gcc -Wall -Wextra` без попереджень і запущено; executable та тестові файли лежать у `build/` і не комітяться.

---

# Частина I. Virtual Memory

## 1. `memory_layout.c`

| Об'єкт | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| function | 0x1028e4548 | 0x102de8548 | 0x102f68548 |
| initialized global | 0x1028ec000 | 0x102df0000 | 0x102f70000 |
| uninitialized global | 0x1028ec008 | 0x102df0008 | 0x102f70008 |
| static | 0x1028ec004 | 0x102df0004 | 0x102f70004 |
| heap allocation | 0x102ef11e0 | 0x1034e91e0 | 0x10376d1e0 |
| local variable | 0x16d51a688 | 0x16d016678 | 0x16ce96678 |

- **Близько одна до одної:** функція (`...548`) лежить окремо; усі global/static змінні — в одній сторінці-блоці (`...c000`–`...c008`).
- Heap-адреса (`0x102ef...`) за кілька МБ від глобальних, не збігається з ними, але в тому самому діапазоні `0x10...`.
- Stack (`0x16d...`) в іншій, значно вищій області.
- Адреси **не однакові** між запусками (ASLR: зсувається база image, heap і stack); зміщення всередині image (`...548`, `...000`) стабільні.
- Це **virtual addresses** у адресному просторі процесу, а не адреси фізичної RAM.

## 2. Memory map (`memory_maps.c`, `vmmap` замість `/proc/PID/maps`)

Один із запусків:

```
main:   0x1043dc4f8
global: 0x1043e4000
heap:   0x104bd51e0     (інший запуск: 0x1017ad1e0)
stack:  0x16ba22688
```

`vmmap` (скорочено):

```
__TEXT        1043dc000-1043e0000  r-x/r-x   memory_maps     ← main лежить тут
__DATA_CONST  1043e0000-1043e4000  r--/rw-
__DATA        1043e4000-1043e8000  rw-/rw-   memory_maps     ← global (0x1043e4000)
Stack Guard   167a24000-16b228000  ---/rwx
Stack         16b228000-16ba24000  rw-/rwx   thread 0        ← stack (0x16ba22688)
```

Для heap (запуск із `heap: 0x1017ad1e0`): `Malloc Tiny 10179c000-101b9c000 rw-/rwx` — адреса всередині цього діапазону. `main` потрапляє в `__TEXT` (`r-x`), `global` — в `__DATA` (`rw-`), stack — у регіон `Stack` (`rw-`). Бібліотеки (`libSystem`, `dyld`) відображаються окремими `__TEXT`-регіонами в `/usr/lib/...`.

Діапазон `A-B` означає від початкової адреси A до кінцевої B (не включно); адреса належить регіону, якщо `A <= addr < B`.

**Permissions.** На macOS `vmmap` показує `поточні/максимальні` права (`r-x/r-x`, `rw-/rwx`). Код має `r-x`, дані `rw-`.
- Код не повинен бути writable, щоб помилка (або атака) не могла змінити інструкції програми; код розділяється між процесами.
- Дані не повинні бути executable, щоб записані туди байти (наприклад, шкідливий код) не можна було виконати. Це **memory protection**: права перевіряються апаратно (MMU) і ОС.

## 3. Page size

`getconf PAGE_SIZE` і `page_size.c`: **16384 bytes** (16 KB) — на Apple Silicon (на Linux/x86-64 було б 4096).

Page number і offset для адрес із Run 1 (`A / 16384`, `A % 16384`):

| Об'єкт | Address | Page number | Offset |
|---|---|---|---|
| function | 0x102bfc548 | 264959 | 1352 |
| global | 0x102c04000 | 264961 | 0 |
| heap | 0x10338d1e0 | 265443 | 4576 |
| stack | 0x16d202688 | 373888 | 9864 |

(Дані з іншого запуску, ніж таблиця вище.) Virtual address = номер віртуальної сторінки + зміщення в сторінці; ОС/MMU відображають сторінку на фізичний frame, зміщення лишається тим самим.

## 4. Heap і virtual memory (`heap_growth.c`)

`malloc(100 MB)` → `Address: 0x7c5e400000`. `ps -o vsz=,rss=` (KB):

| Момент | VSZ (virtual size) | RSS (resident) |
|---|---|---|
| після malloc, до touch | 488 883 728 | 1 680 |
| після touch (запис по одному байту на сторінку) | 488 883 728 | 104 080 |

Після `malloc` у процесі зарезервовано 100 MB віртуального адресного простору, але фізично RAM майже не використано (RSS ≈ 1.7 MB). Після запису по кожній сторінці RSS зросла до ≈ 104 MB: сторінки реально розміщуються у фізичній пам'яті при першому доступі (page fault). VSZ не змінилась. (Велике значення VSZ ≈ 466 GB — особливість macOS: процес резервує великий адресний простір.) Отже, `malloc` ≠ негайне використання стільки ж RAM.

## 5–6. Invalid memory access (`invalid_memory.c`)

```
About to access invalid memory
(процес завершено сигналом SIGSEGV; код виходу 139 = 128 + 11)
```

Інтерактивна shell показала б `Segmentation fault: 11`. Що відбулося: доступ до віртуальної адреси 0 → MMU не знаходить допустимого відображення → апаратний fault → ядро → процес отримує сигнал `SIGSEGV`, який за замовчуванням його завершує.

- ОС не дозволяє писати за адресу 0, щоб помилкова/зловмисна програма не псувала чужу пам'ять чи ядро — це основа ізоляції.
- Segmentation fault **не** означає, що RAM пошкоджена: це програмна помилка (некоректне звернення).
- `strace ./invalid_memory` — не виконано; очікувано в кінці trace: `--- SIGSEGV {si_signo=SIGSEGV, si_code=SEGV_MAPERR, si_addr=NULL} ---` і `+++ killed by SIGSEGV +++`.

---

# Частина II. File Descriptors та I/O

## 7. Стандартні дескриптори (`standard_fds.c`)

```
STDIN  = 0
STDOUT = 1
STDERR = 2
```

`lsof -p PID` для `fd_observer` (stdout у файл, stderr у файл завдання):

```
0u  unix  (socket/pipe)          ← stdin
1w  REG   .../build/fo.out       ← stdout (перенаправлено у файл)
2w  REG   .../tasks/....output   ← stderr (теж файл)
```

Дескриптори 0/1/2 — це **не обов'язково термінал**: залежно від способу запуску вони можуть вказувати на socket, pipe, файл тощо. Тут stdout — звичайний файл, бо я перенаправив його.

## 8. `open()` (`open_file.c`)

```
Opened file descriptor: 3
```
`lsof`:
```
0r CHR /dev/null
1w REG .../build/of.out
2w REG .../tasks/...output
3w REG .../build/example.txt      ← новий дескриптор
```

Дескриптори 0, 1, 2 вже зайняті, тому `open()` повернув наступний вільний — 3. Але програма не повинна розраховувати саме на 3.

**Pathname vs fd:** `"example.txt"` — ім'я файлу в файловій системі; після `open()` ядро повертає `fd` — невеликий номер-«ручку» у таблиці відкритих файлів процесу. Далі `read/write` приймають `fd`, без повторного імені.

## 9. `write()` (`write_file.c`)

```
Requested: 19 bytes
Written:   19 bytes
$ cat output.txt
Hello from write()
```

- `message` лежить у віртуальній пам'яті процесу (у `__TEXT`/стеку).
- `fd` — дескриптор відкритого файла; `size` — скільки байтів просимо записати.
- `write()` повертає кількість **фактично записаних** байтів (або `-1`).
- `write` може записати менше, ніж запитано (partial write), тому правильна програма має дописувати залишок (це реалізовано у `file_copy.c`).

## 10. `read()` (`read_file.c`)

```
Computer Systems
Operating Systems
```

`read()` повертає `> 0` — кількість прочитаних байтів, `0` — кінець файла (EOF), `-1` — помилка. Цикл: читаємо, обробляємо, знову читаємо, доки `0`.

## 11–12. File offset та `lseek()` (`file_offset.c`)

Прогноз: другий `read()` **не** прочитає ті самі байти — offset зсунувся.

```
$ ./file_offset
First:  [Compu]      (… "Compu" — 5 байтів)
Second: [ter S]      ← продовжує з позиції 5

$ ./file_offset seek     (lseek(fd, 0, SEEK_SET) між читаннями)
First:  [Compu]
Second: [Compu]      ← offset повернуто на початок
```

Offset — поточна позиція в відкритому файлі, зберігається ядром; кожен `read/write` її зсуває. **Sequential access** — читання підряд з поточної позиції; **random access** — довільне позиціонування через `lseek` і читання з будь-якого місця.

## 13. Trace для I/O (`strace`) — не виконано

```bash
strace -e trace=openat,read,write,close ./read_file
```

Очікувано на Linux: `openat(AT_FDCWD, "input.txt", O_RDONLY) = 3` → `read(3, "Computer Systems\nO", 16) = 16` → `write(1, ..., 16) = 16` → ... → `read(3, "", 16) = 0` → `close(3) = 0`. На macOS ці виклики — `open`, `read`, `write`, `close`.

## 14. stdout та stderr (`streams.c`)

```
$ ./streams
Normal output
Error output
$ ./streams > normal.txt
Error output                 ← stderr лишився в терміналі
$ cat normal.txt
Normal output                ← stdout потрапив у файл
```

Програма ніколи не змінювалась: вона робить `write(1, ...)` і `write(2, ...)`. Shell перед запуском перенаправив **дескриптор 1** на файл `normal.txt`, а fd 2 лишився в терміналі. Тому redirection працює без змін у коді — це фундаментальна абстракція Unix/POSIX I/O.

## 15–16. Buffering (`buffering.c`)

Реальний вивід (stdout — pipe, `| cat`):

```
$ ./buffering | cat
DABC
$ ./buffering x | cat       # з fflush(stdout) перед write
ABCD
```

`printf("A/B/C")` накопичує символи в stdio-буфері (при виводі не в термінал — повна буферизація); `write(1, "D", 1)` іде одразу в ядро. Тому `D` з'явився першим, а `ABC` — при завершенні програми. `fflush(stdout)` примусово скидає stdio-буфер (виконує `write` для `ABC`) до виклику `write("D")`, і порядок збігається з порядком у коді. Порядок виконання програми ≠ порядок зовнішнього виводу, якщо є різні шари буферизації.

(`strace -e write ./buffering` — не виконано. Очікувано: без `fflush` — `write(1, "D", 1)`, потім `write(1, "ABC", 3)`; з `fflush` — `write(1, "ABC", 3)`, потім `write(1, "D", 1)`.)

---

## Фінальне завдання: `file_copy.c`

Реалізація: `open` (source, `O_RDONLY`) → `open` (destination, `O_WRONLY|O_CREAT|O_TRUNC`) → цикл `read` по 4096 байтів → внутрішній цикл `write`, який обробляє partial write → `close` обох. Лише POSIX I/O (без `fopen`/`fread`/`fwrite`/`system`). Помилки: неправильна кількість аргументів, `open` source/destination (при помилці destination source закривається), `read`, `write`, `close`.

Перевірка:

```
$ ./file_copy source.txt destination.txt ; echo $?   → 0
$ cmp source.txt destination.txt                      → (нічого, однакові)
$ ./file_copy file_copy copy_of_file_copy             → однакові (33864 B)
$ cmp file_copy copy_of_file_copy                     → однакові
$ head -c 100000 /dev/urandom > big.bin ; ./file_copy big.bin big.copy ; cmp ...  → однакові
$ ./file_copy                         → Usage: ./file_copy <source> <destination>   (код 1)
$ ./file_copy nonexist.txt x.txt      → open source: No such file or directory      (код 1)
$ ./file_copy source.txt /nonexistent_dir/x → open destination: No such file or directory (код 1)
```

Той самий цикл копіює і текст, і бінарний файл, бо на рівні `read/write` це просто послідовність **байтів** — ядро не розрізняє «текст» і «не текст».

`strace -e trace=openat,read,write,close ./file_copy source.txt destination.txt` — не виконано. Очікуваний фрагмент (Linux): `openat(..., "source.txt", O_RDONLY) = 3` ↔ `open(argv[1], O_RDONLY)`; `openat(..., "destination.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 4` ↔ другий `open`; `read(3, "...", 4096) = 42` ↔ `read`; `write(4, "...", 42) = 42` ↔ `write`; `read(3, "", 4096) = 0` ↔ EOF; `close(3) = 0`, `close(4) = 0`.

## Повний data path

```
SOURCE FILE
     │ read(source, buffer, 4096)
     ▼
══════════ Kernel ══════════
     │   resolves fd → file, копіює дані у user buffer
     ▼
Process Virtual Memory:  buffer[4096]   (віртуальні сторінки процесу)
     │
     │ write(destination, buffer, n)
     ▼
══════════ Kernel ══════════
     │   resolves fd → file, копіює дані з user buffer
     ▼
DESTINATION FILE
```

## Інтеграційне питання: `read(fd, buffer, sizeof(buffer))`

`buffer` — масив у стеку процесу, тобто діапазон **віртуальних адрес** (кілька сторінок), який MMU відображає на фізичні frames. `fd` — «ручка» відкритого файла в таблиці процесу. Виклик `read` — **system call**: процес переходить у режим ядра; ядро за `fd` знаходить відкритий файл і його поточний offset, виконує I/O і копіює дані у `buffer` за віртуальною адресою процесу (через page table перевіряючи, що ця область належить процесу й доступна для запису), повертає кількість байтів і зсуває offset. Потім керування повертається процесу, і дані лежать у його пам'яті.

## Відповіді на контрольні питання

1. Virtual address — адреса, яку бачить програма в своєму адресному просторі.
2. Physical address — адреса в реальній RAM; virtual відображається в physical за допомогою page tables і MMU.
3. Virtual address space — множина віртуальних адрес, доступних процесу (його «власна» пам'ять).
4. Бо кожен процес має власний адресний простір: та сама віртуальна адреса відображається в різну фізичну пам'ять.
5. Page — блок фіксованого розміру віртуальної пам'яті (тут 16 KB).
6. Page frame — блок такого самого розміру у фізичній пам'яті.
7. Page table — таблиця відображення virtual pages → physical frames (з правами доступу).
8. MMU — апаратний блок, що перетворює virtual address на physical і перевіряє права.
9. TLB — кеш недавніх перетворень адрес у MMU.
10. TLB miss — перекладу немає в кеші, MMU іде в page table; page fault — потрібної сторінки немає в пам'яті/доступ недозволений, і керування отримує ОС.
11. Page fault — виняток при зверненні до сторінки, яка не відображена/не присутня/недоступна.
12. Ні: наприклад, перший доступ до виділеної сторінки або підкачка — нормальні page faults; помилкою є недопустимий доступ.
13. Кожен процес бачить лише свої сторінки; чужі недоступні без відображення.
14. `r` — читання, `w` — запис, `x` — виконання.
15. Щоб не можна було змінити інструкції; код також можна спільно використовувати.
16. Бо `malloc` резервує віртуальний простір; фізична пам'ять виділяється при першому доступі (див. ≈ 1.7 MB → 104 MB RSS).
17. File descriptor — ціле число, що ідентифікує відкритий файл/ресурс у процесі.
18. Pathname — ім'я у файловій системі; fd — «ручка» відкритого ресурсу в межах процесу.
19. 0 — stdin, 1 — stdout, 2 — stderr.
20. `open()` відкриває файл і повертає fd.
21. `read()` повертає кількість прочитаних байтів, 0 при EOF, -1 при помилці.
22. Кінець файла (EOF).
23. Кількість записаних байтів або -1.
24. Бо `write` може записати менше, ніж запитано.
25. Поточна позиція читання/запису у відкритому файлі.
26. Змінює file offset (довільний доступ).
27. `FILE *` — структура C stdio з буфером поверх fd; fd — рівень ядра (POSIX).
28. Через stdio-буферизацію: дані накопичуються й скидаються пізніше.
29. Тимчасове накопичення даних перед передачею, щоб зменшити кількість системних викликів.
30. Скидає буфер stdio, тобто виконує `write` накопичених даних.
31. Бо shell перенаправляє fd 1 на файл перед запуском; програма продовжує писати в fd 1.
32. Бо на рівні `read/write` це просто байти.
33. У віртуальній пам'яті процесу (у стеку, якщо масив локальний); ядро копіює дані туди.
34. fd вказує ядру, який файл; `buffer` — діапазон віртуальних адрес процесу; system call переводить у режим ядра, ядро виконує I/O і копіює дані в пам'ять процесу.

## Висновок

Адреси, які друкує програма, — віртуальні: code, data, heap і stack лежать в окремих регіонах адресного простору з різними правами (`r-x`, `rw-`), а ASLR змінює їх при кожному запуску. Page size тут 16 KB. `malloc(100 MB)` лише резервує адресний простір (RSS ≈ 1.7 MB до запису, ≈ 104 MB після), а недозволений доступ (адреса 0) закінчується `SIGSEGV`. Для I/O процес працює з file descriptors (0/1/2 і далі), `read/write` працюють з offset, `write` може бути частковим, а redirection просто змінює об'єкт, на який вказує fd 1. `printf` буферизується, а `write` — ні, тому порядок виводу може відрізнятися до `fflush`. `file_copy` поєднує обидві теми: дані проходять файл → ядро → buffer у віртуальній пам'яті → ядро → файл. Обмеження: macOS/arm64 без `strace` і `/proc` — розділи `strace` не виконані, адреси й розміри (16 KB page) відрізняються від Linux/x86-64.
