# Lab 04 — Processes

## Середовище і відхилення від методички

Виконано на **macOS (Apple Silicon, arm64)**, а методичка розрахована на Linux. Що це змінює:

| Методичка | Тут (macOS) | Статус |
|---|---|---|
| `/proc/PID/...` | `ps -p`, `ps -o`, `lsof -p`, `vmmap` | замінено аналогами |
| `strace ...` | **немає** (`strace` не встановлено, `dtruss` вимагає `sudo`/пароль) | **не виконано** |
| `readlink /proc/PID/exe` | `lsof -p PID` (рядок `txt`) | замінено |
| `ps -o ... state, cmd` | `ps -o ... state, command` | замінено |

Усі C-програми (fork, wait, exec, zombie, launcher, process_runner) компілюються стандартним POSIX API й **запускалися тут** — їхні результати нижче реальні. Розділи зі `strace` у README позначені: це команди й очікуваний вигляд для Linux, у цьому середовищі вони не запускалися. Якщо їх треба здати з реальним trace, виконайте їх у Linux/Codespaces.

Компіляція: `gcc -Wall -Wextra file.c -o build/file` (без попереджень). Executable-файли лежать у `build/` і не комітяться.

## 1–2. Program vs Process, PID/PPID (`process_info.c`)

Три екземпляри одного `process_info`, запущені одночасно з однієї shell:

| Instance | PID | PPID |
|---|---|---|
| Process 1 | 30615 | 30610 |
| Process 2 | 30616 | 30610 |
| Process 3 | 30617 | 30610 |

`ps -p 30615 -o pid,ppid,stat,etime,comm`:

```
  PID  PPID STAT ELAPSED COMM
30615 30610 SN     00:01 ./process_info
```

- Executable до запуску — звичайний файл на диску (`file process_info` → `Mach-O 64-bit executable arm64`).
- **PID** — ідентифікатор процесу, який присвоює ОС при створенні. Він не властивість файлу: один файл можна запустити багато разів, і кожен запуск отримає свій PID.
- **PPID** — PID батьківського процесу (той, що створив цей); тут 30610 — shell, з якої запускали.
- Тому один executable дав три PID. **Program** — пасивний файл із кодом і даними; **process** — його запущений екземпляр в ОС (з PID, власним адресним простором, станом і ресурсами).
- Після завершення процесу PID зникає: через 30 с `ps -p 30615` нічого не показує.

## 3. Спостереження за процесом (аналог `/proc`)

На macOS `/proc` немає. Аналоги:

| Інформація | Результат (процес 30615) | Команда |
|---|---|---|
| Process name | `process_info` | `ps -o comm`, `vmmap` |
| PID | 30615 | `ps` |
| PPID | 30610 | `ps -o ppid` |
| State | `SN` (S = sleeping, N = nice) | `ps -o stat` |
| Executable | `.../lab04-processes/build/process_info` | `lsof -p PID` (рядок `txt`) |
| Memory map | `__TEXT`, `__DATA_CONST`, stack, dylibs | `vmmap PID` |

- `/proc/PID` (на Linux) — не сам процес, а віртуальне представлення ядра: «вікно» для спостереження за станом процесу. Файлів на диску там немає.
- Коли процес завершується, його запис зникає.
- Корисно, бо робить внутрішній стан процесу видимим для експерименту.

## 4–5. System calls (`hello.c`, `output.c`) — strace не виконано

> На macOS `strace` недоступний. Нижче — що очікується на Linux; **цього trace тут не отримано**.

```bash
strace -e write ./hello
# очікується: write(1, "Hello from process!\n", 20) = 20
```

`write(1, buffer, 20)`: `1` — файловий дескриптор stdout, `buffer` — адреса даних, `20` — кількість байтів; повернене `20` — скільки записано. Шлях: `printf()` → C library → `write` (system call) → kernel → stdout.

Що я бачив **реально** у `output.c`, запущеному з виводом не в термінал (pipe):

```
Output using write
Output using printf
```

Хоча в коді `printf` стоїть першим, текст з `write` з'явився раніше: коли stdout — не термінал, `printf` буферизується в C library і потрапляє в ядро лише при завершенні програми, а `write` — це прямий виклик ядра без буфера. (У терміналі stdout зазвичай рядково буферизований, тому порядок був би «звичайним».) Тому не можна вважати, що кожен `printf()` дорівнює одному `write()` одразу.

- `printf` — бібліотечна функція: форматує текст, буферизує, при потребі викликає системний виклик.
- `write` — тонка обгортка системного виклику: безпосередньо просить ядро записати байти в дескриптор.

## 6–7. `fork()` (`fork_basic.c`)

```
Before fork: PID=30581
PARENT: PID=30581, child PID=30583, fork returned=30583
CHILD:  PID=30583, PPID=30581, fork returned=0
```

Parent PID = 30581; Child PID = 30583; Child PPID = 30581.

- До `fork()` — 1 процес, після успішного — 2.
- Parent отримав PID child (> 0), child — `0`. Так кожен процес може розрізнити свою роль (`pid == 0` → child).
- Один рядок `pid_t pid = fork();` виконується в двох процесах: ядро створює копію процесу, і обидва продовжують з місця після виклику, але з різними значеннями `pid`.
- Порядок виводу не гарантований: у трьох запусках порядок був PARENT→CHILD, CHILD→PARENT, PARENT→CHILD. Після `fork()` parent і child — окремі процеси, порядок задає scheduler.

## 8. `fork()` і пам'ять (`fork_memory.c`)

Прогноз: child **не** побачить `300` (у нього окрема копія змінної).

```
Before fork: value=100, address=0x1043d8000
PARENT: PID=30590 value=300 address=0x1043d8000
CHILD:  PID=30592 value=200 address=0x1043d8000
```

Адреса `&value` однакова, значення різні. Це **віртуальна** адреса: у кожного процесу власний адресний простір, і ця сама віртуальна адреса відображається в різну фізичну пам'ять (після запису copy-on-write створює окрему копію сторінки). Тому однакова віртуальна адреса в двох процесах не означає спільної змінюваної змінної.

## 9. `fork()` під `strace -f` — не виконано

```bash
strace -f -e trace=process ./fork_basic
```

Очікуваний вигляд у Linux: рядок `clone(...)`/`clone3(...)`, що повертає PID child (бібліотека `fork()` реалізована через `clone`), потім `exit_group(0)` для обох процесів. Назва C API (`fork`) не обов'язково збігається з назвою системного виклику.

## 10. `wait()` (`wait_basic.c`)

```
CHILD: working...
CHILD: finished
PARENT: waiting for child 30594
PARENT: child finished
PARENT: child exit status = 42
```

- Під час `wait()` parent **блокується** (спить), не споживає CPU, доки child не завершиться.
- «PARENT: child finished» не може з'явитися раніше, бо `wait()` повертається лише після завершення child.
- `42` — exit status child (значення, яке повернув `main`), а **не** PID.
- `WIFEXITED(status)` перевіряє, що child завершився нормально (а не сигналом), `WEXITSTATUS(status)` дістає код виходу з упакованого `status`.
- (Рядок «PARENT: waiting» з'явився після «CHILD» у виводі, бо stdout був pipe з буферизацією; порядок між процесами не гарантований.)

## 11. `exec()` (`exec_basic.c`, `exec_pid.c`)

```
Before exec: PID=30595
Hello from exec!
```

`perror("execlp")` не виконується, бо успішний `exec` повністю замінює образ програми процесу — код після нього більше не існує.

Перевірка PID (`exec_pid` запускає `show_pid`):

```
Before exec: PID=30596
New program PID=30596
```

Before exec PID = After exec PID = 30596. Новий процес? **Ні.** Нова програма? **Так.** Той самий PID? **Так.**

## 12. `fork + exec + wait` (`fork_exec.c`)

```
PARENT: PID=30597
CHILD before exec: PID=30598
Program started by child
PARENT: created child PID=30598
PARENT: child completed
```

```
        Parent
           │
         fork()
           │
   ┌───────┴───────┐
 Parent          Child
   │               │
   │             exec()  → замінює образ на echo
   │               │
 wait()          echo → exit
   │               │
   ◄───────────────┘
continue
```

- `fork()` — створює новий процес (копію батьківського).
- `exec()` — замінює програму, яку виконує child, на іншу.
- `wait()` — parent чекає завершення child і забирає його exit status.

## 13. `launcher.c`

```
$ ./launcher date      Started child PID=30600  Tue Dec  8 18:37:41 EET 2026  Child exit status: 0
$ ./launcher whoami    Started child PID=30602  alexkrykun                    Child exit status: 0
$ ./launcher uname     Started child PID=30604  Darwin                        Child exit status: 0
$ ./launcher nosuchprog   execlp: No such file or directory   Child exit status: 1
```

Це базовий фрагмент поведінки shell: прочитати назву програми → `fork` → child робить `exec` → parent робить `wait` і показує результат.

## 14. Стани процесу (`states.c`)

`ps -o pid,ppid,state,command -p PID` → стан `SN` (sleeping), `%CPU` = 0.0. Під час `sleep(60)` процес **waiting/sleeping**: він не виконується і не використовує CPU. ОС не витрачає CPU на процес, що чекає лише таймер: ядро знімає його з черги готових процесів і повертає туди, коли спрацює таймер; CPU за цей час виконує інші процеси.

## 15. Zombie (`zombie.c`)

Без `wait()` (child вже завершився, parent ще спить):

```
PARENT: PID=30648, child=30650
  PID  PPID STAT COMMAND
30650 30648 ZN   <defunct>
```

Стан **Z** — zombie: процес завершився, але parent ще не забрав його exit status, тому запис у таблиці процесів лишається. Zombie не виконує інструкцій і не використовує CPU. Після `wait(NULL)` у parent (`./zombie wait`) child зникає:

```
PARENT: wait() called, child reaped
  PID  PPID STAT COMMAND        # порожньо — запис видалено
```

(Коли parent завершується, осиротілий zombie усиновлює init/launchd і прибирає.)

## 16. Кількість процесів при `fork(); fork();` (`fork_count.c`)

Прогноз: 4 виклики `printf` (2² процесів). Результат:

```
PID=30690 PPID=30689
PID=30692 PPID=30690
PID=30693 PPID=30690
PID=30694 PPID=30692
```

Process tree:

```
30690 (original)
 ├── 30692  (перший fork)
 │    └── 30694  (другий fork child 30692)
 └── 30693  (другий fork original)
```

Для трьох `fork()` було б 2³ = 8 процесів (не запускалося).

## 17. `process_runner.c`

```
$ ./process_runner date
Parent PID: 30695
Creating child...

Child PID: 30699
Child PPID: 30695
Executing: date

Tue Dec  8 18:39:02 EET 2026

Child 30699 completed
Exit status: 0

Parent continues
```

- `nosuchprog`: `execlp: No such file or directory`, child завершується з кодом `127`, parent показує `Exit status: 127`.
- `false`: `Exit status: 1`.
- Обробляються помилки `fork` (`perror`), `exec` (`perror` + `_exit(127)`), `waitpid` (`perror`), а також завершення сигналом (`WIFSIGNALED`).

### strace для `process_runner` — не виконано

```bash
strace -f -e trace=process ./process_runner date
```

Очікувані фрагменти на Linux (**тут не отримані**): створення процесу — `clone(...) = <PID child>`; запуск нового образу — `execve("/usr/bin/date", ["date"], ...) = 0`; очікування/завершення — `wait4(<PID>, ..., 0, NULL) = <PID>` та `exit_group(0)`. На macOS фактичні системні виклики: `fork`, `execve`, `wait4`, `exit`.

## Відповіді на контрольні питання

1. Program — файл з кодом на диску; process — його виконуваний екземпляр в ОС.
2. PID — унікальний ідентифікатор процесу.
3. PPID — PID батьківського процесу.
4. Бо кожен запуск створює окремий процес зі своїм PID.
5. `/proc/PID` (Linux) — віртуальна директорія ядра з інформацією про процес (статус, cmdline, maps).
6. System call — запит програми до ядра ОС на виконання привілейованої дії (запис, читання, створення процесу).
7. Звичайний виклик функції виконується в просторі користувача; system call переходить у режим ядра через спеціальний механізм.
8. `strace` показує системні виклики процесу (на Linux).
9. `fork()` створює новий процес — копію поточного.
10. Після одного успішного `fork()` — 2 процеси.
11. Щоб відрізняти child від parent: child отримує `0`.
12. Parent отримує PID child.
13. Ні, у кожного своя копія (окремі адресні простори).
14. Віртуальні адреси відображаються в різну фізичну пам'ять у різних процесів.
15. `exec()` замінює програму, яку виконує процес, на іншу.
16. Ні, новий процес не створюється.
17. PID не змінюється.
18. `wait()` блокує parent до завершення child і збирає його статус.
19. Exit status — код завершення процесу (наприклад, `return 42`), який можна отримати через `wait`.
20. Zombie — завершений процес, чий exit status ще не зібрав parent.
21. Ні, zombie не виконує інструкцій.
22. Ready — готовий, чекає CPU; Running — виконується на CPU; Waiting — чекає події (таймер, I/O).
23. Після `fork()` порядок визначає scheduler, тому він не детермінований.
24. Shell робить `fork` → child `exec` команди → shell `wait`.

## Висновок

Процес — це запущена програма з власним PID, PPID і адресним простором, а не файл. `fork()` створює копію процесу (parent отримує PID child, child — `0`), після чого пам'ять розділена (однакові віртуальні адреси, різні значення), а порядок виконання не гарантований. `exec()` замінює програму в тому самому процесі (PID не змінюється), `wait()` синхронізує parent з child і повертає exit status; без нього завершений child лишається zombie. Комбінація `fork → exec → wait` — основа роботи shell і `process_runner`. Обмеження: на macOS не було `strace` і `/proc`, тому розділи зі `strace` не виконані, а `/proc` замінено `ps`, `lsof`, `vmmap`.
