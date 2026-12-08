# Lab 07 — IPC, pipes, redirection, signals та mini-shell

## Середовище і відхилення від методички

macOS на Apple Silicon (arm64), Apple clang (`gcc`). Усі програми скомпільовано з `gcc -Wall -Wextra` без попереджень і запущено; результати нижче реальні. Executable і згенеровані файли лежать у `build/` і не комітяться.

Відхилення: **`strace` недоступний** (на macOS його немає, `dtruss` вимагає `sudo`-пароль), тому всі розділи «strace» (завдання 3 «strace pipe», пункт 46 «strace mini-shell») **не виконані**. Нижче — команди та очікуваний вигляд для Linux, позначені як очікуваний, а не отриманий вивід. Решта (pipes, `dup2`, signals, mini-shell, `Ctrl+C`) перевірена реально, `Ctrl+C` — у справжньому pseudo-terminal (через `pty` у Python).

---

# Part I. Pipes

## 1. Read/write ends (`pipe_basic.c`)

```
Read end:  3
Write end: 4
Received: Hello through pipe!
```

`pipe()` створює в ядрі буфер і повертає **два** дескриптори: `pipefd[0]` — read end, `pipefd[1]` — write end. Дані, записані у write end, читаються з read end у порядку FIFO.

1. Pipe — **не** regular file: це буфер в пам'яті ядра без імені на диску.
2. До pipe можна застосовувати `read()`/`write()`, бо в POSIX це просто file descriptors; ядро дивиться на тип об'єкта за fd і виконує відповідну операцію.
3. Два дескриптори — бо потік односпрямований, і кожен кінець можна передати/закрити окремо (один процес пише, інший читає).

## 2. Pipe між процесами (`pipe_processes.c`)

```
Child received: Message from parent
```

Descriptor map:

```
Одразу після fork():                    Після закриття непотрібних кінців:

Parent: 3 → pipe read   4 → pipe write   Parent: close(3)       → лише 4 (write)
Child:  3 → pipe read   4 → pipe write   Child:  close(4)       → лише 3 (read)

Parent ──write──▶ [4] PIPE [3] ──read──▶ Child
```

## 3. Що буде без `close()` (`pipe_no_close.c`)

Child читає pipe до EOF (`while read() > 0`). Parent вже закрив свій write end.

| Варіант | Результат |
|---|---|
| child закриває свій write end (`./pipe_no_close`) | `Child got 17 bytes...` → `Child: read returned 0 (EOF)` → `Parent: child exited normally (0)` |
| child **не** закриває свій write end (`./pipe_no_close leak`) | `Child got 17 bytes...`, далі `read()` блокується; через 3 с child вбито `SIGALRM` (14): `EOF так і не прийшов` (весь прогін 3.04 с) |

(`alarm(3)` я додав у child навмисно, щоб демонстрація не зависала назавжди.)

**EOF у pipe.** `read()` повертає 0 (EOF) лише коли pipe порожній **і** всі write ends закриті в усіх процесах. Якщо pipe порожній, але ще існує відкритий write end (навіть у самого reader-а, бо він успадкував його через `fork`), `read()` просто блокується, чекаючи даних. Тому «pipe empty» ≠ EOF.

## 4. `strace` pipe experiment — не виконано

```bash
strace -f -e trace=pipe,pipe2,clone,fork,vfork,read,write,close,wait4 ./pipe_processes
```

Очікувано на Linux: `pipe2([3,4], 0) = 0` → `clone(...) = <PID>` → у parent `close(3)`, `write(4, "Message from parent\n", 20) = 20`, `close(4)`, `wait4(<PID>, ...)`; у child `close(4)`, `read(3, "Message from parent\n", 127) = 20`, `close(3)`, `exit_group(0)`.

---

# Part II. Redirection

## 5. `dup2()` (`dup2_output.c`)

```
$ ./dup2_output
$ cat redirected.txt
This goes to the file
```

```
До:                          Після dup2(fd, 1):        Після close(fd):
fd 1 → terminal              fd 1 ──┐                  fd 1 → redirected.txt
fd 3 → redirected.txt        fd 3 ──┴→ redirected.txt
```

`dup2(fd, STDOUT_FILENO)` робить дескриптор 1 копією `fd`, тобто вказувати на той самий відкритий файл. Код `printf` не змінився — змінився ресурс, на який посилається `stdout`.

## 6. `exec()` + redirection (`redirect_exec.c`)

```
Parent: fork() ──▶ Child: open("ls-output.txt") → dup2(fd,1) → close(fd) → execvp("ls","-l")
Parent: waitpid() → "Parent: ls finished, output saved to ls-output.txt"
```

Файл `ls-output.txt` містить вивід `ls -l` (`total 656`, список файлів). Після успішного `execvp` старий код не продовжується, тому `perror("execvp")` виконується лише при помилці. Дескриптори (в т.ч. перенаправлений fd 1) **зберігаються через `exec`**, тому `ls` пише у файл, не знаючи про це.

## 7. Pipeline `ls -l | wc -l` (`pipeline.c`)

```
$ ./pipeline
      12
$ ls -l | wc -l      # перевірка через справжній shell
      12
```

Descriptor map:

```
Перед dup2():                 Після налаштування:             Після exec():

Child 1: 0 → term in          Child 1: 1 → pipe write         ls  ──stdout──▶ ┐
         1 → term out                  (3,4 закриті)                          PIPE
         3 → pipe read        Child 2: 0 → pipe read          wc  ◀──stdin─── ┘
         4 → pipe write                (3,4 закриті)
Child 2: (те саме)
```

Child 1: `dup2(pipefd[1], STDOUT_FILENO)`, закрити обидва original descriptors, `execvp("ls","-l")`. Child 2: `dup2(pipefd[0], STDIN_FILENO)`, закрити обидва, `execvp("wc","-l")`. **Parent** після створення дітей закриває `pipefd[0]` і `pipefd[1]`, а потім `waitpid` на обох. Якби parent залишив write end відкритим, `wc` ніколи не побачив би EOF і програма зависла б.

---

# Part III. Signals

## 8. `SIGINT` (`signal_int.c`)

Handler (через `sigaction`) використовує `write()`, а не `printf()`. Перевірка (`kill -INT PID`; тут сигнал надіслано командою, бо Ctrl+C у фоновому запуску не тестується):

```
PID: 31767

SIGINT received
```

Процес **лишився живим** (`ps` показує стан `SN`) — handler перехопив сигнал. `printf()` не підходить для handler, бо signal приходить асинхронно щодо звичайного виконання (можливо, посеред самого `printf` чи `malloc`), а `printf` не є async-signal-safe; `write()` належить до async-signal-safe функцій POSIX.

## 9. Parent → child через `kill()` (`signal_parent_child.c`)

| Режим | Вивід |
|---|---|
| `default` (без handler) | `PARENT: sending SIGTERM to child ...` → `PARENT: child killed by signal 15` |
| `handler` (власний handler SIGTERM) | `CHILD: SIGTERM caught by handler, exiting with 7` → `PARENT: child exited with status 7` |

`kill(pid, SIGTERM)` не «вбиває» процес негайно, а **надсилає сигнал**; наслідок залежить від disposition: default — завершення, handler — виконується код handler-а.

## 10. `SIGKILL`

`kill -KILL PID` для `signal_int` (який перехоплює `SIGINT`): після `SIGINT` процес жив (`SN`), після `SIGKILL` зник (`ps -p` порожній). Спроба встановити handler:

```
$ ./signal_parent_child sigkill
sigaction(SIGKILL) failed: Invalid argument
```

Для `SIGKILL` (і `SIGSTOP`) handler встановити не можна — ядро гарантує, що адміністратор/ОС завжди може завершити процес, навіть якщо програма зависла або зловмисна.

| Signal | Призначення | Можна перехопити? |
|---|---|---|
| `SIGINT` | переривання з клавіатури (Ctrl+C) | так |
| `SIGTERM` | ввічливий запит завершитись (дефолт для `kill`) | так |
| `SIGKILL` | примусове завершення ядром | **ні** |
| `SIGCHLD` | надсилається батьку, коли child завершився/змінив стан | так (за замовч. ігнорується) |

---

# Part IV. Mini-shell (`mini_shell.c`)

## Архітектура

```
myshell> ──read (fgets)──▶ parse (strtok: токени, ">", "|")
   │
   ├─ exit      → вихід з циклу (сам shell)
   ├─ cd [dir]  → chdir() у процесі shell (без fork)
   ├─ cmd [> f] → fork → child: SIGINT=DFL, [open+dup2 для ">"], execvp ; parent: waitpid
   └─ a | b     → pipe → fork child1 (stdout→pipe) + fork child2 (stdin←pipe)
                  parent закриває обидва кінці, waitpid(child1), waitpid(child2)
```

Підтримуються: прості команди з аргументами, `cd`, `exit`, `>` (перенаправлення stdout, також для останньої команди pipeline), **одна** pipe `a | b`. Не підтримуються лапки, змінні, `>>`, `<`, `&`, `;`, `&&` та кілька pipe (за методичкою). `system()` не використовується.

Обробка помилок: `fork`, `pipe`, `open` (ім'я файла у повідомленні), `dup2`, `execvp` (`myshell: cmd: No such file or directory`, код 127), `chdir` (`cd: /nonexistent: No such file or directory`), `waitpid` (повторюється при `EINTR`), синтаксичні помилки (`ls |`, `> x`, `echo >`) — shell лишається живим.

### Чому `cd` — built-in

Якби `cd` виконувався у child (`fork → chdir → exit`), змінилась би поточна директорія **лише child-процесу**, який одразу завершується; parent shell лишився б у старій директорії. Робоча директорія — властивість процесу, тому `chdir` має викликатися в процесі самого shell. Так само `exit` має завершити сам shell, а не child.

## Результати перевірки (stdin з pipe, `cd` спершу в `/tmp`)

```
myshell> pwd
/Users/.../lab07-ipc-shell/build/sandbox
myshell> ls -l
total 0
myshell> echo Hello Systems
Hello Systems
myshell> cd /tmp
myshell> pwd
/private/tmp                 ← (на macOS /tmp — symlink на /private/tmp)
myshell> echo test > test.txt
myshell> cat test.txt
test                         ← redirection працює
myshell> ls -l | wc -l
      17                      ← pipeline працює
myshell> cat /etc/hosts | grep localhost
127.0.0.1	localhost
::1             localhost
myshell> nosuchcmd
myshell: nosuchcmd: No such file or directory     ← shell не завершується
myshell> cd /nonexistent
cd: /nonexistent: No such file or directory
myshell> echo still alive
still alive
myshell> exit
```

Також: `Ctrl+D` (EOF на stdin) коректно завершує shell, а `ls |`, `> x` дають повідомлення про синтаксичну помилку без завершення.

## `Ctrl+C` (у справжньому pseudo-terminal)

Стратегія: shell виконує `signal(SIGINT, SIG_IGN)`; child перед `exec()` відновлює `SIGINT → SIG_DFL`. Тест (`sleep 30`, потім `Ctrl+C`, потім `echo still-running`):

```
myshell> sleep 30
^C[terminated by signal 2]
myshell> echo still-running
still-running
myshell> exit
shell exit status: 0
```

`Ctrl+C` надіслано всій foreground-групі: `sleep` (default disposition) завершився сигналом 2, а shell (ігнорує SIGINT) лишився живим і показав новий prompt.

## `strace` mini-shell — не виконано

```bash
strace -f -e trace=process,pipe,pipe2,dup2,openat,close,read,write ./mini_shell
```

Очікуваний вигляд на Linux для `echo hello > output.txt`: `clone(...)` (↔ `fork`) → у child `openat(AT_FDCWD, "output.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 3` (↔ `open`) → `dup2(3, 1) = 1` (↔ `dup2`) → `close(3)` → `execve("/bin/echo", ["echo","hello"], ...)` (↔ `execvp`); у parent `wait4(<PID>, ...)` (↔ `waitpid`). Для `ls | wc -l`: `pipe2([3,4], 0)` (↔ `pipe`) → два `clone` → у children `dup2(4,1)`/`dup2(3,0)`, `close(3)`, `close(4)`, два `execve` → у parent `close(3)`, `close(4)` і два `wait4`.

---

## Відповіді на контрольні питання

1. **IPC** (Inter-Process Communication) — механізми обміну даними між процесами (pipes, signals, сокети, shared memory).
2. `pipe()` створює однонапрямлений буфер у ядрі й два дескриптори.
3. `pipefd[0]` — read end.
4. `pipefd[1]` — write end.
5. Бо pipe — це file descriptor, а `read/write` працюють з будь-якими fd.
6. Копії всіх дескрипторів parent (в т.ч. обидва кінці pipe), що вказують на ті самі відкриті об'єкти.
7. Щоб read-кінець міг отримати EOF і щоб не тримати зайві ресурси; зайвий write end блокує EOF.
8. Коли pipe порожній і всі write ends закриті.
9. `reader` не отримає EOF і зависне (наприклад, `wc` чекатиме вічно).
10. `dup2(old, new)` робить `new` копією `old` (закриваючи `new`, якщо він був відкритий).
11. У child: `open(file)` → `dup2(fd, STDOUT_FILENO)` → `close(fd)` → `exec`.
12. Бо вона пише у fd 1, а shell підмінив, на що fd 1 вказує; код не змінюється.
13. `pipe()`, два `fork()`, у першому stdout→write end, у другому stdin←read end, закрити зайві кінці, `exec` обох програм.
14. fd 1 (stdout).
15. fd 0 (stdin).
16. Signal — асинхронне повідомлення процесу від ядра/іншого процесу.
17. Pipe передає потік даних; signal — лише короткий номер події без даних.
18. `kill()` надсилає сигнал процесу (не обов'язково завершує його).
19. `SIGTERM` можна перехопити й завершитись «м'яко»; `SIGKILL` — ні, процес завершується примусово.
20. Щоб ядро завжди мало гарантований спосіб зупинити процес.
21. Сигнал переривання (Ctrl+C), за замовчуванням завершує процес.
22. `printf` не async-signal-safe: може бути викликаний посеред іншого `printf`/`malloc` і пошкодити стан.
23. Функція, яку безпечно викликати з signal handler (наприклад, `write`, `_exit`).
24. Shell — звичайна програма, що використовує system calls (`fork`, `exec`, `wait`...), а не частина ядра.
25. Створює child-процес для виконання команди.
26. Замінює програму child на потрібну команду.
27. Щоб shell дочекався завершення команди і забрав її статус (без zombie).
28. Бо `chdir` змінює поточну директорію лише того процесу, що його викликав.
29. Бо завершити shell може лише сам shell.
30. `system()` передає всю роботу іншому shell і приховує механізми, які ми вивчаємо.
31. Відкриті дескриптори зберігаються (за замовчуванням), тому redirection, зроблений до `exec`, діє у новій програмі.
32. `pipe()` створює канал, `fork()` дає дітям його кінці, `dup2()` підключає їх до stdin/stdout.
33. Бо обидва процеси запущені одразу й обмінюються даними через буфер pipe, поки працюють.
34. Writer отримує `SIGPIPE` (або `EPIPE` від `write()`), якщо немає жодного read end.
35. Обидва кінці pipe (`close(pipefd[0])`, `close(pipefd[1])`) — інакше reader не побачить EOF.

## Висновок

`fork` + `execvp` + `waitpid` складають основу запуску команд, `dup2` змінює ресурс за стандартним дескриптором (redirection), а `pipe` разом із двома `fork` та `dup2` створює pipeline; обов'язково закривати зайві кінці pipe, інакше EOF не настає (експеримент `pipe_no_close leak` це підтвердив). Сигнали — окремий механізм: `SIGINT`/`SIGTERM` можна перехопити, `SIGKILL` — ні, а handler має використовувати лише async-signal-safe функції. Mini-shell інтегрує все: built-in `cd`/`exit` виконуються в самому shell, зовнішні команди — у child-процесах, `>` та `|` реалізовано через `open`/`pipe` + `dup2`, а `Ctrl+C` не завершує shell, бо він ігнорує SIGINT, а child відновлює default. Обмеження: macOS/arm64 без `strace`, тому розділи зі `strace` не виконані.
