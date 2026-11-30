# XV6-book 学习笔记
## Chapter 1
> 环境：xv6

---

## 目录

1. [总览](#1-总览)
2. [核心模型：fd 表、打开文件描述、inode](#2-核心模型fd-表打开文件描述inode)
3. [fork：调用一次，返回两次](#3-fork调用一次返回两次)
4. [exec 族：用新程序替换当前进程](#4-exec-族用新程序替换当前进程)
5. [O_CLOEXEC 与 fcntl(F_DUPFD)](#5-o_cloexec-与-fcntlfd_fdupfd-0)
6. [dup 族：复制文件描述符](#6-dup-族复制文件描述符)
7. [pipe：匿名管道](#7-pipe匿名管道)
8. [经典代码分析](#8-经典代码分析)
9. [wc 与 grep：文本统计与过滤](#9-wc-与-grep文本统计与过滤)
10. [chdir：切换当前工作目录](#10-chdir切换当前工作目录)
11. [link 与 unlink：硬链接与删除](#11-link-与-unlink硬链接与删除)
12. [常见坑清单](#12-常见坑清单)
13. [速查表](#13-速查表)

---

## 1. 总览

| 系统调用 | 一句话作用 | 关键点 |
|---|---|---|
| `fork()` | 复制出一个新进程 | 调用一次，父进程返回子 PID，子进程返回 0 |
| `exec*()` | 用新程序替换当前进程映像 | 成功不返回；PID、fd 表、cwd 保留 |
| `dup()` / `dup2()` | 复制文件描述符 | 共享同一个"打开文件描述"，偏移量共享 |
| `pipe()` | 创建单向字节流通道 | `fd[0]` 读、`fd[1]` 写；写端全关才 EOF |
| `chdir()` | 切换进程的当前工作目录 | 只影响本进程；`cd` 是它的 Shell 封装 |
| `link()` | 给已有 inode 增加一个名字 | 硬链接；`nlink++`；不复制数据 |
| `unlink()` | 删除一个目录项（名字） | `nlink--`；`nlink==0` 且无 fd 引用才释放数据 |

Shell 的三大功能就是这些调用的组合：

- 重定向 `>` / `<`：`open` + `dup2`
- 管道 `|`：`pipe` + `fork` + `dup2` + `exec`
- 后台 `&`、顺序 `;`：`fork` + `wait` 的控制逻辑

---

## 2. 核心模型：fd 表、打开文件描述、inode

理解 `dup`、`pipe`、重定向的关键，是分清三层：

```
进程 A 的 fd 表           系统级"打开文件描述"            文件
┌─────────────┐          ┌────────────────────┐
│ 0 → ────────┼─────────▶│ offset = 0         │
│ 1 → ────────┼──┐       │ flags  = O_WRONLY  │──────▶ out.txt (inode)
│ 2 → ...     │  │       │ refcount = 2       │
│ 3 → ────────┼──┘       └────────────────────┘
└─────────────┘           ▲ 1 和 3 指向同一个它
```

| 层次 | 归属 | 内容 |
|---|---|---|
| **fd 表** | 每个进程一份 | fd 编号 → 打开文件描述的指针；per-fd 的 `FD_CLOEXEC` |
| **打开文件描述** | 系统级，`open()` 创建 | 文件偏移量、状态标志、引用计数 |
| **inode** | 文件系统级 | 文件类型、大小、权限、数据块地址、链接计数 |

三条结论：

1. `dup` 复制的是**第一层的指针**，不新建第二层 → 副本**共享偏移量**。
2. `open` 每次都新建一个打开文件描述 → 各自独立偏移。
3. `fork` 复制 fd 表，但子进程的 fd 与父进程指向**同一批打开文件描述** → 共享偏移。

---

## 3. fork：调用一次，返回两次

### 3.1 返回值

```c
pid_t pid = fork();
```

| 进程 | 返回值 |
|---|---|
| 父进程 | 新子进程的 PID（> 0） |
| 子进程 | **0** |
| 失败 | -1（父进程中） |

`fork() == 0` 的含义是"**我是刚创建出来的子进程**"。

### 3.2 两次 `if (fork() == 0)` 不是同一个 fork

经典管道代码里常出现：

```c
if (fork() == 0) { /* 子进程 A：echo */ }
if (fork() == 0) { /* 子进程 B：wc   */ }
```

父进程**调用了两次 fork**，创建了两个不同的子进程：

```
父进程 P
  ├── fork() #1 ──▶ 子进程 A（返回 0，进第一个 if）
  │                  P 得到 A 的 PID，跳过第一个 if
  ├── fork() #2 ──▶ 子进程 B（返回 0，进第二个 if）
  │                  P 得到 B 的 PID，跳过第二个 if
  └── close 两端、wait 两次
```

子进程 A 在第一个 `if` 里 `exec` 成功（或失败后 `_exit`），**永远不会执行到第二个 fork**。最终进程数为 3。

### 3.3 继承关系

| 属性 | fork 后 |
|---|---|
| fd 表 | 复制；指向同一批打开文件描述，**共享偏移量** |
| 当前工作目录 | 继承 |
| 信号处理 | 继承（但子进程的 pending 信号清空） |
| 地址空间 | 写时复制（COW），逻辑上独立 |

`exec` 之后：fd 表保留（CLOEXEC 的除外）、cwd 保留、PID 不变。

### 3.4 子进程的退出

- exec 失败后必须 `_exit()`，不能 `return` 或 `exit()`；
- 用 `_exit` 而不是 `exit`：跳过 `atexit` 和 stdio 刷新，避免把父进程继承来的缓冲区再刷一遍；
- 约定 `_exit(127)` 表示"命令没找到/无法执行"，与 Shell 的 127 一致。

---

## 4. exec 族：用新程序替换当前进程

### 4.1 功能

把当前进程的**代码段、数据段、堆、栈**整体替换成另一个可执行文件，从头执行。

- **不创建新进程**：PID 不变；
- **成功时不返回**：`exec` 之后的代码不会执行；
- 失败才返回 `-1` 并设置 `errno`（`ENOENT`、`EACCES`、`ENOEXEC` 等）。

### 4.2 六个变体

| 后缀 | 含义 |
|---|---|
| `l` (list) | 参数逐个列出，以 `NULL` 结尾 |
| `v` (vector) | 参数放在 `char *argv[]` 数组里 |
| `p` (path) | 自动在 `PATH` 中搜索程序 |
| `e` (environment) | 自己指定环境变量 `envp` |

| 函数 | 原型 |
|---|---|
| `execl` | `int execl(const char *path, const char *arg, ..., NULL);` |
| `execv` | `int execv(const char *path, char *const argv[]);` |
| `execlp` | `int execlp(const char *file, const char *arg, ..., NULL);` |
| `execvp` | `int execvp(const char *file, char *const argv[]);` |
| `execle` | `int execle(const char *path, const char *arg, ..., NULL, char *const envp[]);` |
| `execve` | `int execve(const char *path, char *const argv[], char *const envp[]);` ← 真正的系统调用 |

```c
/* 方式一：列表 + 搜索 PATH */
execlp("ls", "ls", "-l", "/tmp", (char *)NULL);

/* 方式二：数组 + 绝对路径 */
char *argv[] = { "ls", "-l", "/tmp", NULL };
execv("/bin/ls", argv);

/* 方式三：带自定义环境变量 */
char *envp[] = { "PATH=/bin:/usr/bin", "HOME=/root", NULL };
execle("/bin/ls", "ls", "-l", (char *)NULL, envp);
```

### 4.3 参数怎么理解：哪个是"新程序"，哪个是"旧程序"

> **第一个参数 = 要加载的文件（新程序）；第二个参数 = `argv[0]`（新程序自称的名字）；"旧程序" = 调用 exec 的当前进程，无参数。**

以 `execlp("ls", "ls", "-l", "/tmp", NULL)` 为例：

| 位置 | 值 | 角色 |
|---|---|---|
| 第 1 个参数 | `"ls"` | 新程序文件（`p` → 去 PATH 找） |
| 第 2 个参数 | `"ls"` | `argv[0]`，新程序看到的名字 |
| 第 3 个参数 | `"-l"` | `argv[1]` |
| 第 4 个参数 | `"/tmp"` | `argv[2]` |
| 第 5 个参数 | `NULL` | 变参结束标志 |

`execv` 的数组形式更直观：路径 `/bin/ls` **不在 argv 里**，argv 只有程序名和参数。

`argv[0]` 可以随意写：

```c
execl("/bin/ls", "我是ls", "-l", (char *)NULL);   /* 跑的仍是 ls，ps 里显示"我是ls" */
```

典型例子：登录 shell 用 `argv[0] = "-bash"` 告诉 bash "我是登录 shell"。

### 4.4 `argv[1]`、`argv[2]` 有什么用

它们就是**新程序的命令行参数**，由新程序自己解释，exec 只负责搬运：

- `-l`：`ls` 的选项，长格式；
- `/tmp`：`ls` 的操作数，要列的目录。

不同组合：

| exec 调用 | 等价命令 | 效果 |
|---|---|---|
| `execlp("ls","ls",NULL)` | `ls` | 列当前目录 |
| `execlp("ls","ls","-l",NULL)` | `ls -l` | 列当前目录，长格式 |
| `execlp("ls","ls","/tmp",NULL)` | `ls /tmp` | 列 /tmp |
| `execlp("ls","ls","-l","/tmp",NULL)` | `ls -l /tmp` | 列 /tmp，长格式 |

同样的参数给 `echo`，它不解析选项，会原样打印 `-l /tmp`。**参数含义是目标程序的约定，不是 exec 的规则。**

新程序 `main` 里看到的：

```
argc = 3
argv[0] = "ls"
argv[1] = "-l"
argv[2] = "/tmp"
argv[3] = NULL   （不计入 argc）
```

### 4.5 必须知道的细节

| 细节 | 说明 |
|---|---|
| fd | 默认保留（CLOEXEC 除外）→ 这是重定向能生效的前提 |
| 信号 | caught 的处理函数重置为默认；忽略的信号继续保持忽略 |
| `atexit` | 不执行 |
| stdio 缓冲区 | **不自动 flush** |
| PID / PPID / cwd / umask | 保留 |
| 环境变量 | 由 `envp` 决定；`execv`/`execl` 等隐式使用 `environ` |

### 4.6 `environ` 是什么

`environ` 是 C 库提供的全局变量（`<unistd.h>`），指向一个以 `NULL` 结尾的 `"NAME=value"` 字符串数组：

```c
char *environ[] = {
    "PATH=/usr/local/bin:/usr/bin:/bin",
    "HOME=/root",
    NULL
};
```

`execve(path, argv, environ)` 表示"让新程序**继承**当前环境"。传自定义数组则新程序只看到那一套。

`main` 的第三个参数 `envp` 与 `environ` 指向同一份数据，`getenv()` 读的就是它。

### 4.7 exec 失败的标准写法

```c
execlp("ls", "ls", "-l", (char *)NULL);
perror("execlp ls");   /* 只有失败才会到这里 */
_exit(127);            /* 必须退出：否则子进程继续执行父进程逻辑 */
```

---

## 5. O_CLOEXEC 与 fcntl(fd, F_DUPFD, 0)

### 5.1 `O_CLOEXEC`

创建 fd 时**原子地**设置 `FD_CLOEXEC` 标志；进程成功 `execve` 后，内核自动关闭该 fd。

```c
int fd = open("secret.log", O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
pipe2(fd, O_CLOEXEC);
dup3(oldfd, newfd, O_CLOEXEC);
socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
fcntl(fd, F_DUPFD_CLOEXEC, 0);
```

**为什么需要**：不设 CLOEXEC 时，fork+exec 的子进程会继承父进程的所有 fd，造成：

1. fd 泄漏；
2. 管道 EOF 永远等不到（子孙进程还攥着写端）；
3. 安全问题（子进程能读写父进程的文件/socket）；
4. 监听 socket 被 CGI 子进程继承等经典 bug。

**为什么必须原子**：先 `open` 再 `fcntl(F_SETFD)` 之间有多线程 fork+exec 的竞态窗口；`O_CLOEXEC` 一步完成。

细节：

- 只在 exec **成功**时关闭；exec 失败则 fd 仍在；
- exec 之前 fd 正常可用；
- `dup`/`dup2` 复制出的新 fd 会**清除** `FD_CLOEXEC`，要保留用 `F_DUPFD_CLOEXEC`。

### 5.2 `fcntl(oldfd, F_DUPFD, 0)`

> 复制 `oldfd`，返回一个**编号 ≥ 第三个参数**的最小可用 fd。

第三个参数为 0 时：

```c
int newfd = fcntl(oldfd, F_DUPFD, 0);   /* 完全等价于 dup(oldfd) */
```

第三个参数可以指定下限：

```c
int fd = fcntl(oldfd, F_DUPFD, 10);     /* 得到 >= 10 的空闲 fd */
```

### 5.3 四种复制方式对比

| 调用 | 新 fd 编号 | 目标已占用时 | 新 fd 的 CLOEXEC |
|---|---|---|---|
| `dup(fd)` | 最小可用 | —— | 清除 |
| `dup2(fd, n)` | **恰好 n** | **原子关闭原 n** | 清除 |
| `fcntl(fd, F_DUPFD, n)` | **≥ n 的最小可用** | 什么都不关 | 清除 |
| `fcntl(fd, F_DUPFD_CLOEXEC, n)` | ≥ n 的最小可用 | 什么都不关 | **设置** |

一句话：**`dup2` 是"占坑"，`F_DUPFD` 是"找坑"。**

---

## 6. dup 族：复制文件描述符

### 6.1 语义

```c
int dup(int oldfd);                          /* 最小可用编号 */
int dup2(int oldfd, int newfd);              /* 精确指定，原子关闭旧目标 */
int dup3(int oldfd, int newfd, int flags);   /* 可带 O_CLOEXEC */
```

- 复制后两个 fd 指向**同一个打开文件描述**：共享偏移量、状态标志；
- 各自有独立的 fd 标志（CLOEXEC）；
- `close` 一个只是引用计数减一，减到 0 才真正关闭文件。

### 6.2 最直观的例子：把 `printf` 重定向到文件

```c
printf("1. 这行在终端\n");

int fd = open("out.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
dup2(fd, STDOUT_FILENO);   /* 1 号 → out.txt */
close(fd);

printf("2. 这行进 out.txt\n");
perror("3. 这行也进 out.txt");
```

**实际运行结果**（终端）：

```
1. 这行在终端
3. 这行也进 out.txt: Success
```

`out.txt` 里是：

```
2. 这行进 out.txt
```

解释：

1. 第 1 行打印时 1 号还指向终端；终端是行缓冲，遇到 `\n` 立即刷出；
2. `dup2` 后 1 号指向 `out.txt`，第 2 行写进文件，终端看不到；
3. **`perror` 永远写 stderr（2 号）**，2 号没被重定向，所以出现在终端；
4. `Success` 是 `perror` 追加的 `strerror(errno)`，此时 `errno == 0`，表示"Success"，并不代表重定向成功。

> 易错点：`perror` 写的是 fd 2，不是 fd 1。
> 缓冲陷阱：若程序启动时 stdout 就连着文件/管道（块缓冲），`dup2` 之前没 flush 的内容会在 `dup2` 之后才刷出，落到文件里。重定向前应 `fflush(stdout)`。

### 6.3 证明共享偏移量

```c
int fd1 = open("x.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
int fd2 = dup(fd1);

write(fd1, "AAA", 3);   /* 偏移 0 → 3 */
write(fd2, "BBB", 3);   /* 共享偏移，从 3 继续 → 6 */
/* 结果：x.txt = "AAABBB" */
```

对比打开两次（两个独立的打开文件描述，各自偏移为 0）：

```c
int fd1 = open("x.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
int fd2 = open("x.txt", O_WRONLY);
write(fd1, "AAA", 3);
write(fd2, "BBB", 3);   /* 从 0 开始写，覆盖了 AAA */
/* 结果：x.txt = "BBB" */
```

### 6.4 保存与恢复：临时重定向

```c
int saved = dup(STDOUT_FILENO);          /* 备份 1 号 */
int fd = open("out.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
dup2(fd, STDOUT_FILENO);
close(fd);

printf("这句话进文件\n");

dup2(saved, STDOUT_FILENO);              /* 还原 */
close(saved);

printf("这句话回终端\n");
```

这就是"备份 → 覆盖 → 还原"模式，日志库、测试框架、Shell 实现里常见。

### 6.5 `close(0); dup(p[0]);` 的经典技巧

xv6 没有 `dup2`，常用：

```c
close(0);        /* 空出 0 号 */
dup(p[0]);       /* 最小可用 fd 就是 0 → stdin 变成管道读端 */
close(p[0]);     /* 关掉多余的原始 fd */
```

等价于 `dup2(p[0], 0)`，但后者是**原子**的。多线程程序里 `close + dup` 存在竞态，应直接用 `dup2`。

### 6.6 `0644` 是什么

```c
open("/tmp/xyz", O_WRONLY | O_CREAT | O_TRUNC, 0644);
```

- 开头的 `0` 表示**八进制**，`0644` = 八进制 644，不是十进制 644；
- 三位分别对应 属主 / 属组 / 其他人：

| 数字 | 权限 |
|---|---|
| 6 = 4+2 | `rw-` |
| 4 | `r--` |
| 4 | `r--` |

- 所以 `0644` = `rw-r--r--`；
- 只在 `O_CREAT` 创建文件时生效；
- 实际权限 = `mode & ~umask`（常见 umask 022 → 0644；umask 077 → 0600）。

---

## 7. pipe：匿名管道

### 7.1 基本语义

```c
int pipe(int fd[2]);              /* fd[0] 读端，fd[1] 写端 */
int pipe2(int fd[2], int flags);  /* 可加 O_CLOEXEC / O_NONBLOCK */
```

| 特性 | 说明 |
|---|---|
| 方向 | **单向**：`fd[0]` 只能读，`fd[1]` 只能写 |
| 数据 | **字节流，无消息边界**（写 100 字节可能分几次读到） |
| 容量 | Linux 默认 64KB；xv6 为 512 字节 |
| 阻塞 | 写满则阻塞；读空则阻塞 |
| EOF | **所有写端关闭**后，`read` 返回 0 |
| 异常 | 所有读端关闭后仍写 → `SIGPIPE`，`write` 返回 `EPIPE` |
| 生命周期 | 匿名，所有 fd 关闭后自动销毁 |

### 7.2 必须关闭不用的端

| 进程 | 必须关闭 | 原因 |
|---|---|---|
| 写端进程 | 自己的读端 | 避免 fd 泄漏；否则读者死亡时写端察觉不到 |
| 读端进程 | 自己的写端 | **否则永远等不到 EOF** |
| 父进程 | 两端 | 父进程若留着写端，子进程读不到 EOF |

> **最常见的挂死原因**：某个进程还持有写端 → 读端永远等不到 EOF。

### 7.3 管道 vs 临时文件

```bash
echo hello world | wc
echo hello world >/tmp/xyz; wc </tmp/xyz
```

两者输出都是 `1 2 12`，但：

| 维度 | 临时文件 | 管道 |
|---|---|---|
| 数据落盘 | 是 | 否（内核缓冲区） |
| 生命周期 | 手动删除，可能残留 | 全 fd 关闭自动销毁 |
| 两个阶段 | 串行（`;`） | 并行（`\|`） |
| 数据长度 | 受磁盘限制 | 流式，任意长 |
| 背压 | 无 | 有（写满阻塞） |
| 命名/安全 | 全局名字，有竞争和 symlink 风险 | 匿名，无此问题 |
| 可重复读 | 可以 | 一次性 |
| 随机访问 | 可以 `seek` | 不行 |
| 跨无关进程 | 可以（靠文件名） | 不行（需 FIFO/socket） |

经典反例：

```bash
yes | head -n 1                  # 正常结束
yes > /tmp/x; head -n 1 /tmp/x   # 永远跑不完，磁盘先满
```

### 7.4 Shell 命令对应的系统调用

| Shell 写法 | 底层动作 |
|---|---|
| `cmd > file` | `open(O_WRONLY\|O_CREAT\|O_TRUNC)` + `dup2(fd, 1)` + `exec` |
| `cmd < file` | `open(O_RDONLY)` + `dup2(fd, 0)` + `exec` |
| `a \| b` | `pipe` + 两次 `fork` + 两次 `dup2` + 两次 `exec` |
| `a ; b` | 顺序执行，第一个 `wait` 完再启动第二个 |
| `a &` | 后台执行，父进程不 `wait` |

注意：

```bash
wc </tmp/xyz     # wc 读 stdin，输出 "1 2 12"
wc  /tmp/xyz     # wc 自己打开文件，输出 "1 2 12 /tmp/xyz"
```

`<` 是重定向，`wc` 不知道文件名；直接跟文件名是传参。

---

## 8. 经典代码分析

### 8.1 `ls -l | wc -l`：两个子进程 + 一个管道

```c
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void)
{
    int fd[2];
    if (pipe(fd) == -1) { perror("pipe"); return 1; }

    /* 子进程 1：ls -l，结果写入管道 */
    pid_t p1 = fork();
    if (p1 == 0) {
        close(fd[0]);                                  /* 不用读端 */
        if (dup2(fd[1], STDOUT_FILENO) == -1) {        /* 管道写端 → stdout */
            perror("dup2"); _exit(127);
        }
        close(fd[1]);                                  /* 已复制，关掉原 fd */
        execlp("ls", "ls", "-l", (char *)NULL);
        perror("execlp ls"); _exit(127);
    }

    /* 子进程 2：wc -l，从管道读 */
    pid_t p2 = fork();
    if (p2 == 0) {
        close(fd[1]);
        if (dup2(fd[0], STDIN_FILENO) == -1) {         /* 管道读端 → stdin */
            perror("dup2"); _exit(127);
        }
        close(fd[0]);
        execlp("wc", "wc", "-l", (char *)NULL);
        perror("execlp wc"); _exit(127);
    }

    /* 父进程：两个 fd 都必须关，否则 wc 等不到 EOF */
    close(fd[0]);
    close(fd[1]);

    waitpid(p1, NULL, 0);
    waitpid(p2, NULL, 0);
    return 0;
}
```

执行过程：

```
父进程 P
  ├── fork → 子进程 A：close(fd[0]) → dup2(fd[1],1) → close(fd[1]) → exec ls
  ├── fork → 子进程 B：close(fd[1]) → dup2(fd[0],0) → close(fd[0]) → exec wc
  └── close(fd[0]); close(fd[1]); waitpid × 2
```

### 8.2 xv6 版：`echo "hello world" | wc`

```c
int p[2];
char *argv[2];

argv[0] = "wc";
argv[1] = 0;                 /* NULL 结束 */

pipe(p);
if (fork() == 0) {
    close(0);                /* 空出 0 号 */
    dup(p[0]);               /* 管道读端落到 0 号 = stdin */
    close(p[0]);             /* 关掉多余的原读端 */
    close(p[1]);             /* 关键：不持有写端，否则永远等不到 EOF */
    exec("/bin/wc", argv);   /* xv6 的 exec 是 exec(path, argv) */
} else {
    close(p[0]);             /* 父进程不读 */
    write(p[1], "hello world\n", 12);
    close(p[1]);             /* 所有写端关闭 → 子进程读到 EOF */
}
```

输出：

```
1 2 12
```

即 1 行、2 个词、12 个字节（`hello world\n` = 5 + 1 + 5 + 1 = 12）。

fd 表演变（子进程）：

| 时刻 | fd 表 |
|---|---|
| fork 后 | 0/1/2 终端，3 p[0]，4 p[1] |
| `close(0)` | 0 号空出 |
| `dup(p[0])` | 0 号 = 管道读端（和 3 同对象，refcount=2） |
| `close(p[0])` | 3 号关闭 |
| `close(p[1])` | 4 号关闭 |
| `exec` 后 | wc 看到：0 管道读端、1 终端、2 终端 |

注意点：

- xv6 的 `exec(path, argv)` 不是 POSIX 的 `execve`，它不做 PATH 搜索，路径要写绝对路径；
- 没有 `wait(0)`：父进程可能先退出，输出与提示符可能交错；
- 没有错误检查：真实代码需要 `perror` + `_exit`。

等价的 Linux/POSIX 写法：

```c
int p[2];
pipe(p);
if (fork() == 0) {
    dup2(p[0], STDIN_FILENO);
    close(p[0]); close(p[1]);
    execl("/usr/bin/wc", "wc", (char *)NULL);
    perror("execl"); _exit(127);
}
close(p[0]);
write(p[1], "hello world\n", 12);
close(p[1]);
wait(NULL);
```

### 8.3 逐句拆解 `if (p1 == 0) { ... }`

```c
if (p1 == 0) {
    close(fd[0]);
    if (dup2(fd[1], STDOUT_FILENO) == -1) {
        perror("dup2"); _exit(127);
    }
    close(fd[1]);
    execlp("ls", "ls", "-l", (char *)NULL);
    perror("execlp ls"); _exit(127);
}
```

| 代码 | 作用 | 为什么 |
|---|---|---|
| `if (p1 == 0)` | 判断自己是子进程 | fork 在子进程返回 0 |
| `close(fd[0])` | 关闭管道读端 | 只写不读；避免 fd 泄漏；写端自己持有读端会掩盖"读者已死" |
| `dup2(fd[1], STDOUT_FILENO)` | 让 1 号指向管道写端 | 重定向；`dup2` 原子关闭旧 1 号；新 1 号不带 CLOEXEC，能跨 exec |
| `perror("dup2"); _exit(127)` | dup2 失败时退出 | 不退出会带着错误状态继续跑 |
| `close(fd[1])` | 关闭原始写端 | 1 号已持有同一对象，refcount 2→1；避免泄漏进 ls |
| `execlp("ls","ls","-l",NULL)` | 替换成 ls | 成功不返回；fd 表保留，ls 的 stdout 就是管道 |
| `perror("execlp ls"); _exit(127)` | exec 失败时退出 | 防止子进程继续执行父进程逻辑（再 fork） |

### 8.4 为什么 `ls` 不知道自己在往管道写

`exec` 只换程序，不换 fd 表。`ls` 启动后 fd 1 仍指向管道，它只是普通地 `write(1, ...)`；内核按 fd 表把数据送进管道。`ls` 可能通过 `isatty(1)` 发现不是终端，从而不加颜色、改用块缓冲。

---

## 9. wc 与 grep：文本统计与过滤

### 9.1 wc 是什么

`wc` 全称 **word count**，是统计文本的工具。它从**标准输入或文件**读入内容，统计：

- 行数（lines）
- 单词数（words）
- 字节数（bytes）
- 字符数（chars，`-m`）

基础语法：

```bash
wc [选项] [文件]
```

不加选项时，默认输出三个值：

```
行数  单词数  字节数
```

> **单词的定义**：以**空白字符**（空格、Tab、换行）分隔的一串字符。
> `wc` 没有文件名参数时读**标准输入**；给多个文件时会额外输出一行 `total`。

常用选项：

| 选项 | 含义 | 说明 |
|---|---|---|
| `-l` | 只统计**行数** | 数的是换行符 `\n` 的个数 |
| `-w` | 只统计**单词数** | 以空白分隔 |
| `-c` | 只统计**字节数** | 不是字符数 |
| `-m` | 只统计**字符数** | 多字节编码下与 `-c` 不同 |

示例（GNU `wc` 在读取文件参数时会在末尾附带文件名，下面为了简洁省略了文件名）：

```bash
$ wc file.txt
2 3 21

$ wc -l file.txt
2

$ wc -w file.txt
3

$ wc -c file.txt
21
```

> 注意：`wc -l` 统计的是**换行符个数**。如果文件最后一行没有换行符，这一行不会被计入。

### 9.2 grep 是什么

`grep` 按行做文本匹配（Global Regular Expression Print），默认输出**匹配到的行**：

```bash
grep [选项] 模式 [文件...]
```

它经常和 `wc` 通过管道组合：**grep 负责筛选，wc 负责计数**。

### 9.3 与 grep 组合

| 命令 | 作用 | 输出示例 |
|---|---|---|
| `grep fork sh.c` | 输出 sh.c 里所有包含 fork 的行 | 匹配到的源码行 |
| `grep fork sh.c \| wc -l` | 统计 sh.c 中包含 fork 的行数 | `3` |
| `grep -c fork sh.c` | 直接统计匹配行数（等价上一行） | `3` |
| `grep -l fork *.c` | 输出**含有 fork 的文件名**，一个文件一行 | `a.c`<br>`b.c` |
| `grep -l fork *.c \| wc -l` | 统计有多少个文件里面包含 fork | `2` |
| `grep -o fork sh.c \| wc -l` | 统计 fork 这个字符串**出现总次数**（同一行多个也计数） | `4` |
| `grep -n fork sh.c` | 输出匹配行，同时带上行号 | `2:fork();` |
| `wc file.txt` | 默认：行数 单词数 字节数 | `2 3 21` |
| `wc -l` | 只统计行数 | 数字 |
| `wc -w` | 只统计单词数 | 数字 |
| `wc -c` | 只统计字节数 | 数字 |

> 表格源代码里，单元格中的 `|` 必须写成 `\|`，否则会被解析成表格分隔符、把表格拆坏。

### 9.4 选项口诀

grep 的选项：

- `-c`：**count**，统计匹配的**行数**（不是匹配次数）
- `-l`：**list**，只列出匹配到的**文件名**
- `-o`：**only**，只输出匹配到的关键词，每个一行，用来算**总出现次数**
- `-n`：**number**，输出匹配行的行号

`wc` 的选项：

- `wc -l`：数输入有多少**行**
- `wc -w`：数**单词**数
- `wc -c`：数**字节**数
- `wc -m`：数**字符**数

> 特别容易混：`grep -c` 是"匹配行数"，`wc -c` 是"字节数"。同名不同义。

### 9.5 典型用法与原理

```bash
# 统计包含 fork 的行数
grep fork sh.c | wc -l

# 统计含有 fork 的文件个数
grep -l fork *.c | wc -l

# 统计 fork 出现的总次数（一行两次算两次）
grep -o fork sh.c | wc -l
```

`grep ... | wc -l` 能工作，靠的正是前面讲的管道：

- `grep` 的 stdout 通过 `dup2` 接到管道写端；
- `wc` 的 stdin 通过 `dup2` 接到管道读端；
- `grep` 每输出一行，`wc` 就收到一行，最后 `wc -l` 数换行符个数。

`grep -c` 自己就能数完，不需要管道——结果与 `grep ... | wc -l` 相同，但少启动一个进程。

### 9.6 注意点

| 场景 | 说明 |
|---|---|
| 一行里有多个匹配 | `grep -c` 只算 **1 行**；`grep -o ... \| wc -l` 算**多次** |
| 最后一行没有换行符 | `wc -l` 会少算一行（它数的是 `\n`） |
| 没有匹配 | `grep` 退出码为 1（不是 0），在 `set -e` 或 `&&` 链里要小心 |
| 二进制文件 | grep 可能只输出 `Binary file ... matches`，可用 `grep -a` 强制按文本处理 |
| 文件名含空格 | `grep -l` 仍是一行一个文件名，`wc -l` 计数不受影响 |
| 递归搜索 | `grep -rl 模式 目录 \| wc -l` 统计有匹配的文件数 |

## 10. chdir：切换当前工作目录

### 10.1 作用

> 把当前进程的 cwd 切换为指定目录；之后所有**相对路径**从新目录开始解析。

```c
chdir("/a");
int fd = open("b", O_RDONLY);   /* 实际打开 /a/b */
int fd2 = open("/b", O_RDONLY); /* 绝对路径不受影响 */
```

- 成功返回 0，失败 -1（`ENOENT` / `ENOTDIR` / `EACCES`）；
- 只改进程自己的属性，不创建/删除/移动任何文件；
- Linux 上需要对目标目录有 **x 搜索权限**（不需要 r）；
- xv6 没有权限检查。

### 10.2 cwd 指针

xv6 里 cwd 是 `struct proc` 的字段：

```c
struct proc {
    ...
    struct inode *cwd;   /* 指向一个目录 inode */
    ...
};
```

`chdir` 的内核动作：

```c
ip = namei("/a");              /* 路径解析，引用 +1 */
if (ip->type != T_DIR) return -1;
iput(p->cwd);                  /* 释放旧目录引用 */
p->cwd = ip;                   /* 指向新目录 inode */
```

Linux 里 cwd 是 `struct path`（dentry + mount），本质仍指向目录 inode。

### 10.3 作用范围与继承

| 场景 | cwd 是否改变 |
|---|---|
| 进程自己 `chdir` | 改变 |
| `fork` 子进程 | 继承父进程当时的 cwd |
| `exec` | 保留 |
| 子进程 `chdir` | 只改子进程，父进程不变 |
| 一个终端里 `cd` | 只改该 shell 进程 |
| 多线程（Linux） | 同进程的线程共享 cwd |

所以 C 程序里 `chdir("/tmp")` 后退出，Shell 的 cwd 不变：

```bash
$ pwd
/root
$ ./demo
程序内部 cwd = /tmp
$ pwd
/root
```

### 10.4 `cd` 与 `chdir` 的关系

| | `chdir` | `cd` |
|---|---|---|
| 层次 | 系统调用（内核） | Shell 内建命令（用户态） |
| 参数处理 | 一个路径 | `cd`、`cd -`、`~user`、`CDPATH` 等 |
| 副作用 | 只改 cwd | 还更新 `PWD`、`OLDPWD`，打印/报错 |

```c
cd /a   → chdir("/a")
cd      → chdir($HOME)
cd -    → chdir($OLDPWD)
cd ..   → chdir("..")
```

**为什么 `cd` 必须是内建**：cwd 是每进程私有的。如果 Shell fork 子进程去 `chdir`，改的只是子进程，Shell 自己不变。xv6 shell 源码里就有注释：

```c
// Chdir must be called by the parent, not the child.
```

同理：

```bash
(cd /tmp)        # 子 shell 里 cd，不影响当前 shell
cd /tmp | cat    # 管道里的 cd 在子进程执行，也不影响
```

### 10.5 别和 chroot 混淆

- `chdir("/a")`：换当前工作目录，根 `/` 不变；
- `chroot("/a")`：换进程看到的根目录，`/` 变成 `/a`。

### 10.6 `./demo` 是什么意思

- `.` = 当前目录；`/` = 路径分隔符；`./demo` = 当前目录下的 `demo`；
- Shell 默认只去 `PATH` 列出的目录找命令，不搜索当前目录（安全考虑），所以直接敲 `demo` 会 `command not found`；
- `./demo` 是相对路径，明确指定当前目录，且文件需要有可执行权限（x）；
- `../demo` = 上一级目录；`/tmp/demo` = 绝对路径。

---

## 11. link 与 unlink：硬链接与删除

### 11.1 模型：目录项 + inode

目录本身是一个文件，内容是"名字 → inode 号"的表：

```
目录（内容是一张表）                  inode 表
┌──────────────────┐
│ "a"  → inode 7   │──────────┐
│ "b"  → inode 7   │──────────┤
└──────────────────┘          ▼
                          inode #7
                          type  = 普通文件
                          nlink = 2
                          size  = ...
                          addrs = [数据块...]
```

- inode 保存元数据和数据块地址；
- 目录项只是名字到 inode 的映射；
- 多个目录项指向同一 inode = **硬链接**。

### 11.2 `link("a", "b")`

```c
open("a", O_CREATE | O_WRONLY);   /* xv6：两参数 open */
link("a", "b");
```

- 目录里新增 `"b" → 7`；
- inode 的 `nlink` 变为 **2**；
- **不复制数据**。

结果：

- 读写 `a` 与读写 `b` 完全等价（同一份数据、同一组元数据）；
- `fstat` 两者：`st_ino` 相同，`st_nlink` 都是 2；
- `chmod a` 也会改变 `b` 的权限。

限制：

| 限制 | 原因 |
|---|---|
| 不能跨文件系统 | inode 号只在单个文件系统内唯一 |
| 不能给目录建硬链接 | 会形成目录环 |
| `b` 已存在则失败（`EEXIST`） | `link` 不覆盖 |
| `a` 必须存在 | 不能链接不存在的 inode |

> Linux 写法：`int fd = open("a", O_CREAT | O_WRONLY, 0644); link("a", "b");`
> 图中是 xv6 写法：`O_CREATE`、两参数 `open`。

### 11.3 `unlink("a")`

做两件事：

1. 从目录删除 `"a" → 7`；
2. inode 的 `nlink` 减 1（2 → 1）。

**数据不删**，因为 `b` 还指着它。真正释放需要**同时满足**：

1. `nlink == 0`（没有目录项）；
2. 没有进程打开它（fd 引用计数为 0）。

此时内核才回收 inode 和数据块。

### 11.4 打开着但被删除的文件

```bash
rm big.log      # unlink，nlink 变 0
```

若某进程还开着它：磁盘空间**不释放**；`ls` 看不到，`df` 却显示空间没回来；直到进程关闭 fd 或退出。`lsof +L1` 可查看。

### 11.5 无名临时文件惯用法

```c
fd = open("/tmp/xyz", O_CREATE | O_RDWR);
unlink("/tmp/xyz");
```

效果：

- 名字立即消失，别的进程无法打开/链接它；
- fd 仍引用 inode，可正常读写；
- 关闭 fd 或进程退出时自动释放；
- 不会残留文件（崩溃也会被内核回收）；
- 无文件名冲突、无 symlink 攻击面。

这是 `tmpfile()` 的实现思路；Linux 还有 `open("/tmp", O_TMPFILE | O_RDWR, 0600)`。

### 11.6 硬链接 vs 符号链接

| | 硬链接（`link` / `ln`） | 符号链接（`symlink` / `ln -s`） |
|---|---|---|
| 本质 | 目录项指向同一 inode | 新 inode，内容是目标路径字符串 |
| 跨文件系统 | 不行 | 可以 |
| 链接目录 | 不行 | 可以 |
| 原文件删除后 | 数据仍可通过其他硬链接访问 | 变成悬空链接 |
| inode 号 | 与原文件相同 | 不同 |
| 命令 | `ln a b` | `ln -s a b` |

### 11.7 动手验证

```bash
echo hi > a
ln a b
ls -li a b        # 两行 inode 号相同，第二列 nlink = 2
rm a              # unlink("a")
cat b             # 仍然输出 hi
ls -l b           # nlink 变成 1
```

### 11.8 目录的 nlink

`ls -l` 看目录时，第二列通常是 **2 + 子目录个数**：

- 每个目录至少有 `.`（自己）和 `..`（父目录中的一项）；
- 每多一个子目录，父目录多一个 `..` 指向它，`nlink` +1。

---

## 12. 常见坑清单

| 坑 | 后果 | 正确做法 |
|---|---|---|
| 管道读端进程不关写端 | 永远等不到 EOF，挂死 | 读端进程 `close(写端)` |
| 父进程不关写端 | 同上 | 父进程 `close` 两端 |
| `dup2` 后不关原 fd | fd 泄漏进 exec 的程序 | `dup2` 后 `close(oldfd)` |
| exec 失败后不退出 | 子进程继续执行父进程逻辑 | `perror` + `_exit(127)` |
| 用 `exit` 而不是 `_exit` | 继承的 stdio 缓冲区被重复刷新 | 子进程用 `_exit` |
| 忘记 `NULL` 结束 argv | 变参越界，未定义行为 | 最后传 `(char *)NULL` |
| 以为 `perror` 写 stdout | 重定向后错误信息跑错地方 | `perror` 固定写 stderr |
| 忘记 `fflush` 就重定向 | 缓冲区内容落到错误目标 | 重定向前 `fflush` |
| `close + dup` 代替 `dup2` | 多线程下有竞态 | 用原子的 `dup2` |
| 临时文件不删 | 残留、读到旧数据 | 用 `open + unlink` 或管道 |
| 认为 `cd` 能在子进程生效 | 当前 shell 目录不变 | `cd` 必须是内建 |
| 把 `0644` 当十进制 | 权限完全错误 | 八进制必须带前导 0 |
| 硬链接跨文件系统 | `EXDEV` 失败 | 用符号链接 |
| 删除打开中的文件以为空间释放 | `df` 不降 | 等 fd 关闭或进程退出 |
| 把 `grep -c` 当成"匹配总次数" | 一行多个匹配只算 1 行 | 用 `grep -o ... \| wc -l` |
| 用 `wc -l` 数行 | 最后一行没有换行符会少算 | 保证文件以 `\n` 结尾，或用 `awk 'END{print NR}'` |

---

## 13. 速查表

### 13.1 系统调用

| 调用 | 原型 | 作用 |
|---|---|---|
| `fork` | `pid_t fork(void);` | 复制进程；父得子 PID，子得 0 |
| `execve` | `int execve(const char *path, char *const argv[], char *const envp[]);` | 替换进程映像（唯一真正的 exec 系统调用） |
| `dup` | `int dup(int oldfd);` | 复制到最小可用 fd |
| `dup2` | `int dup2(int oldfd, int newfd);` | 复制到指定 fd，原子关闭旧目标 |
| `pipe` | `int pipe(int fd[2]);` | 创建管道 |
| `pipe2` | `int pipe2(int fd[2], int flags);` | 带 flags（CLOEXEC/NONBLOCK）的管道 |
| `open` | `int open(const char *path, int flags, ...);` | 打开/创建文件 |
| `close` | `int close(int fd);` | 关闭 fd（引用计数减一） |
| `read` / `write` | `ssize_t read(int, void *, size_t);` | 读写 |
| `wait` / `waitpid` | `pid_t wait(int *);` | 等待子进程 |
| `chdir` | `int chdir(const char *path);` | 切换 cwd |
| `getcwd` | `char *getcwd(char *buf, size_t size);` | 获取 cwd |
| `link` | `int link(const char *old, const char *new);` | 创建硬链接 |
| `unlink` | `int unlink(const char *path);` | 删除目录项 |
| `symlink` | `int symlink(const char *target, const char *linkpath);` | 创建符号链接 |
| `fstat` | `int fstat(int fd, struct stat *buf);` | 获取 inode 信息（`st_ino`、`st_nlink`） |

### 13.2 常用常量

| 常量 | 值 | 含义 |
|---|---|---|
| `STDIN_FILENO` | 0 | 标准输入 |
| `STDOUT_FILENO` | 1 | 标准输出 |
| `STDERR_FILENO` | 2 | 标准错误 |
| `O_RDONLY` | 0 | 只读 |
| `O_WRONLY` | 1 | 只写 |
| `O_RDWR` | 2 | 读写 |
| `O_CREAT` / `O_CREATE` | — | 不存在则创建（Linux / xv6 拼写不同） |
| `O_TRUNC` | — | 打开时截断 |
| `O_APPEND` | — | 追加写 |
| `O_CLOEXEC` | — | exec 时关闭 |
| `FD_CLOEXEC` | — | per-fd 的 close-on-exec 标志 |

### 13.3 三种重定向的本质

```c
/* 1. 文件重定向 */
int fd = open("out.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
dup2(fd, STDOUT_FILENO);
close(fd);

/* 2. 管道 */
int p[2];
pipe(p);
dup2(p[1], STDOUT_FILENO);   /* 写端 → stdout */
dup2(p[0], STDIN_FILENO);    /* 读端 → stdin  */

/* 3. 保存/恢复 */
int saved = dup(STDOUT_FILENO);
dup2(fd, STDOUT_FILENO);
/* ... */
dup2(saved, STDOUT_FILENO);
close(saved);
```

---

## 14.  dirent 和 stat 结构体
| 结构体/头文件 | 核心作用 | 关键字段 | 使用场景 |
| ---- | ---- | ---- | ---- |
| struct dirent<br>kernel/dirent.h | 目录条目，代表目录里的一条记录 | ushort inum：inode号<br>char name[DIRSIZ]：文件名 | open打开目录，循环read读取，遍历获取目录内文件名 |
| struct stat<br>kernel/stat.h | 文件元信息，保存文件本身属性 | type：文件类型（T_DIR / T_FILE）<br>inum：inode号<br>size：文件大小 | 传入完整路径调用stat()，获取文件属性、判断是否为目录 |

- 配合逻辑
`dirent`：`名字` → `inum（编号）`
内核拿着这个 `inum`，去 inode 表里面找到对应的 inode 结构体，才能拿到文件属性。
`stat` 系统调用做的就是这件事：
传入路径 → 找到 dirent → 拿到 inum → 根据 inum 读出完整 inode 信息，填充到 `struct stat`。

## 结语

- **fork** 造进程，**exec** 换程序，**dup** 换 fd 指向，**pipe** 造通道；
- Shell 的重定向与管道，就是这四者的固定组合；
- **chdir** 换的是进程的"当前位置"，**link/unlink** 管的是目录项与 inode 的链接计数；
- **grep** 筛选、**wc** 计数，是管道最常见的落地组合；
- 记住两个"计数"：**打开文件描述的引用计数**（close 减一）和 **inode 的 nlink**（unlink 减一）——文件真正死亡，要两个都归零。


## Chapter 2
### 2.1 内核态与用户态

| 概念 | 所属层面 | 含义 | 主要特点 |
| ---- | ---- | ---- | ---- |
| 用户态（User Mode） | CPU 运行模式 | CPU 执行普通应用程序时的受限模式 | 不能直接执行特权指令，不能随意访问内核资源 |
| 内核态（Kernel Mode） | CPU 运行模式 | CPU 执行操作系统内核代码时的特权模式 | 可以执行特权指令，管理硬件、内存、进程等资源 |
| 普通用户（Normal User） | 操作系统权限 | 具有普通访问权限的用户身份 | 只能访问自己有权限的系统资源 |
| 管理员（root / Administrator） | 操作系统权限 | 具有较高系统管理权限的用户身份，比如以管理员身份打开Powershell | 可以执行更多系统管理操作 |
| 系统调用（System Call） | 操作系统接口 | 用户程序请求内核提供服务的机制 | 通过系统调用入口从用户态进入内核态 |
| 模式切换（Mode Switch） | CPU 运行机制 | CPU 在用户态与内核态之间切换 | 不一定发生进程切换 |

### 2.2 & 2.3 微内核与整体内核
>微内核更注重安全性、可靠性和模块化；整体内核更注重性能和模块之间的高效协作。

| 比较维度 | 微内核（Microkernel） | 整体内核（Monolithic Kernel） |
| ---- | ---- | ---- |
| 内核规模 | 通常较小 | 通常较大 |
| 内核态代码 | 尽可能少 | 包含更多操作系统功能 |
| 安全性 | 攻击面通常较小 | 内核代码较多，潜在攻击面较大 |
| 可靠性 | 服务之间故障隔离能力较好 | 内核模块发生严重错误可能导致系统崩溃 |
| 模块通信 | 通常需要 IPC 消息传递 | 内核模块之间通常可以直接函数调用 |
| 通信开销 | 可能存在额外开销 | 通常较低 |
| 性能 | 可能受到 IPC 和调度开销影响 | 通常具有性能优势 |

### 2.4 整体内核与微内核在进程交互上的区别，各自 IPC 的作用

- 整体内核与微内核的进程交互特点
| 对比方面 | 整体内核（Monolithic Kernel） | 微内核（Microkernel） |
| ---- | ---- | ---- |
| 核心特点 | 大部分 OS 服务（文件系统、设备驱动、进程管理等）都在内核态运行 | 内核只保留必要的基础功能，许多 OS 服务放在用户态运行 |
| 内核模块之间的交互 | 通常通过直接函数调用完成 | 内核内部模块也可以通过函数调用完成 |
| 用户进程与 OS 服务的交互 | 用户进程通过系统调用进入内核，由内核调用相应模块 | 用户进程通常通过 IPC 向用户态服务进程发送请求 |
| 不同用户进程之间的交互 | 仍然需要 IPC 等进程间通信机制 | 同样需要 IPC 等进程间通信机制 |
| 典型特点 | 内核内部调用直接，通常开销较小，但内核规模较大 | 服务隔离性较好，但服务之间的通信可能带来额外开销 |

- IPC 在两种内核架构中的作用
| 对比方面 | 整体内核 | 微内核 |
| ---- | ---- | ---- |
| 是否支持 IPC | 支持 | 支持 |
| IPC 的主要用途 | 实现不同用户进程之间的通信 | 除了用户进程之间的通信，还大量用于用户态 OS 服务之间的协作 |
| 内核模块之间是否需要 IPC | 通常不需要，直接函数调用即可 | 通常不需要，内核内部模块可以直接函数调用 |
| 用户态服务之间是否需要 IPC | 普通用户态进程之间需要 IPC | 独立运行的用户态服务之间通常需要 IPC |
| IPC 的重要程度 | 是进程通信的一种机制，但不是内核模块协作的主要方式 | 是微内核架构中非常重要的协作机制 |

> 注意： IPC（Inter-Process Communication，进程间通信）和上下文切换（Context Switch）是两个不同的概念：
> IPC：解决进程之间如何交换数据、传递消息的问题。
> 上下文切换：解决 CPU 如何从一个进程切换到另一个进程执行的问题。
> 同步 IPC 可能导致进程阻塞，进而触发上下文切换；但二者并不必然同时发生。
>在整体内核架构中，进程之间交互不一定要用到 IPC ，如果是进程与内核模块的交互可以直接通过函数调用实现。而在微内核架构中，进程之间的交互一般要用到 IPC 作为“中转”，IPC会接受并处理一个进程的请求，并在完成请求的操作后返回信息到发送请求的进程中。


- 结合例子理解两者的交互过程（Shell读取文件）
| 交互步骤 | 整体内核（以 xv6 为例） | 微内核（典型设计） |
| ---- | ---- | ---- |
| ① Shell 发起请求 | Shell 调用 read() 系统调用 | Shell 向文件系统服务发送 IPC 请求 |
| ② 请求进入内核 | 通过系统调用进入内核态 | 通过 IPC 机制请求内核协助传递消息 |
| ③ 执行文件读取 | 内核直接调用文件系统模块的函数 | 用户态 File Server 接收请求并执行文件读取 |
| ④ 返回结果 | 内核将读取结果返回给 Shell | File Server 通过 IPC 返回读取结果 |

>图例
- 整体内核
```c
用户进程 A
    |
    | read() 系统调用
    v
内核
    |
    | 直接函数调用
    v
文件系统模块
    |
    | 返回结果
    v
用户进程 A

// 这里不需要通过 IPC 消息让文件系统模块处理请求。但如果是两个用户进程之间通信，仍然可以使用管道、共享内存等 IPC 机制。
```

- 微内核
```c
Shell 进程
    |
    | 发送 IPC 消息
    v
微内核
    |
    | 转发消息
    v
File Server 进程
    |
    | 处理请求
    v
返回结果

为什么不能直接函数调用？

// 因为 Shell 和 File Server 是两个独立进程，通常拥有不同的虚拟地址空间。Shell 不能像调用自己程序内部的函数一样，直接调用 File Server 中的函数并让它在 File Server 的进程上下文中执行。因此，需要借助 IPC 机制完成通信。
```

### 2.5 用户堆栈与内核堆栈
1. 基本区别

| 对比方面 | 用户堆栈（User Stack） | 内核堆栈（Kernel Stack） |
|---|---|---|
| 所在空间 | 用户空间 | 内核空间 |
| 所在位置 | 物理内存（RAM） | 物理内存（RAM） |
| 地址类型 | 虚拟地址 | 虚拟地址 |
| 主要用途 | 保存用户态函数调用信息 | 保存内核态函数调用信息 |
| 保存内容 | 局部变量、返回地址、函数参数等 | 内核函数的局部变量、返回地址、函数参数等 |
| 使用者 | 用户态程序 | 内核代码 |
| 访问权限 | 用户态程序可以访问自己的用户堆栈 | 普通用户态程序不能直接访问 |
| 分配方式 | 通常由操作系统为线程分配 | 通常由操作系统为每个线程分配 |
| 生命周期 | 通常随线程创建和退出而分配、释放 | 通常随线程创建和退出而分配、释放 |
| 系统调用 | 用户程序进入内核执行时，通常会从用户堆栈切换到内核堆栈 |
| 内核堆栈数量 | 通常每个线程都有独立的用户堆栈 |通常每个线程都有独立的内核堆栈
>用户堆栈与内核堆栈都是虚拟地址，它们通过页表映射到相对固定的物理位置中（这里一般是内存中）


2. 与上下文切换的关系

| 对比方面 | 说明 |
|---|---|
| 用户堆栈 | 保存用户态函数调用信息，切换出去后内容通常仍然保留 |
| 内核堆栈 | 保存内核态函数调用信息，线程被切换出去后，其内核执行现场通常仍然保留 |
| CPU 寄存器 | 保存 RIP、RSP、RBP 等执行状态 |
| PCB / 线程控制块 | 操作系统用于保存和管理进程或线程的执行状态 |
| 上下文切换 | 保存当前线程的执行状态，恢复另一个线程之前保存的执行状态 |
| 恢复执行 | 线程重新获得 CPU 后，可以从之前暂停的位置继续执行 |
>可以结合二轮招新题的“快照”那题理解

3. 重要理解

  - 1. 用户堆栈和内核堆栈都是真实存在于内存中的区域，不是 CPU 内部的分区。
  - 2. 两者通常使用虚拟地址，通过页表映射到物理内存。
  - 3. 虚拟地址通常相对固定，但物理页映射在特定情况下可以改变。
  - 4. 系统调用通常涉及用户态与内核态之间的切换，但不一定发生进程上下文切换。
  - 5. 上下文切换时，操作系统保存和恢复寄存器等执行状态，但不会简单地把整个用户堆栈复制到内核堆栈。
  - 6. 一个线程通常同时拥有自己的用户堆栈和内核堆栈。


### 2.6
![alt text](image.png)  







## Chapter 4
### 4.4 fetchstr , copyinstr 与 walkaddr
- 三者之间的关系总结

| 函数 | 所在文件 | 核心作用 | 主要调用关系 |
| ---- | ---- | ---- | ---- |
| walkaddr() | vm.c | 查询用户虚拟地址对应的物理地址，检查用户页映射 | 被 copyinstr() 等函数使用 |
| copyinstr() | vm.c | 将用户空间字符串复制到内核空间 | 调用 walkaddr() 获取物理地址 |
| fetchstr() | syscall.c | 获取系统调用传入的字符串参数 | 调用 copyinstr() |

- 工作流示意图
```
用户程序
   |
   | exec("/bin/ls", argv)
   v
进入内核态
   |
   v
fetchstr(addr, buf, max)
   |
   v
copyinstr(pagetable, buf, addr, max)
   |
   v
walkaddr(pagetable, va)
   |
   v
查询用户虚拟地址对应的物理地址
   |
   v
复制字符串到内核缓冲区
   |
   v
内核安全地使用 buf
```


