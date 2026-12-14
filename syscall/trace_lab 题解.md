# Trace Lab 题解
## 目录
- [xv6 系统调用工作流](#xv6-系统调用工作流以-trace-为例)



## 该 Lab 修改过的文件（按修改程度从简单到复杂排列）
- 

| 修改程度 | 文件 | 修改内容 | 新增函数 / 声明及其作用 |
|---|---|---|---|
| 1 | `Makefile` | 在 `UPROGS` 中添加 `$U/_trace` | 无。将 trace 用户程序加入 xv6 的编译和文件系统镜像构建过程。 |
| 2 | `kernel/syscall.h` | 添加系统调用编号 `#define SYS_trace 22` | 无。定义 trace 系统调用对应的编号。 |
| 3 | `user/user.h` | 添加 `int trace(int);` | `int trace(int mask);`：声明用户空间的 trace 函数，接收一个整数掩码参数。 |
| 4 | `user/usys.pl` | 添加 `entry("trace");` | 无。生成 trace 系统调用的用户空间汇编入口，使用户程序能够通过 `ecall` 进入内核。 |
| 5 | `kernel/proc.h` | 在 `struct proc` 中添加 `int trace_mask;` | 无。为每个进程保存自己的系统调用追踪掩码，决定哪些系统调用需要被追踪。 |
| 6 | `kernel/sysproc.c` | 实现 `sys_trace()` | `uint64 sys_trace(void);`：通过 `argint(0, &mask)` 获取用户传入的掩码，将其保存到当前进程的 `trace_mask` 中，成功返回 0，失败返回 -1。 |
| 7 | `kernel/proc.c` | 修改 `fork()`，添加 `np->trace_mask = p->trace_mask;` | 无。使子进程继承父进程的追踪掩码，从而让 trace 设置能够传递给后续创建的子进程。 |
| 8 | `kernel/syscall.c` | 添加 `sys_trace()` 的外部声明；在 `syscalls[]` 中注册 trace；新增 `syscall_names[]`；修改 `syscall()` | `extern uint64 sys_trace(void);`：声明在 `sysproc.c` 中实现的系统调用处理函数。<br><br>`syscall_names[]`：建立系统调用编号与系统调用名称之间的映射。<br><br>修改 `syscall()`：执行系统调用后，根据 `trace_mask` 判断是否需要输出追踪信息，输出 PID、系统调用名称和返回值。 |



## xv6 系统调用工作流（以 trace 为例）
### 工作流图例
>完整版
```
【阶段一】构建期：先把“名字、号码、存根”准备好
──────────────────────────────────────────────
  Makefile          UPROGS 加 $U/_trace、$U/_sysinfotest
  user/user.h       int trace(int);  struct sysinfo;  int sysinfo(...);
  user/usys.pl      entry("trace");  entry("sysinfo");
  kernel/syscall.h  #define SYS_trace 22 / SYS_sysinfo 23
        │
        │ make
        ▼
  usys.pl ──perl──> usys.S ──as──> usys.o ──ld──> trace / sysinfotest
                       │
                       └─ #include "kernel/syscall.h"，SYS_trace 展开为 22
──────────────────────────────────────────────

【阶段二】运行期：一次 trace(32) 的完整旅程
──────────────────────────────────────────────
  [用户态]
    │ trace(32)                        参数 32 → a0
    ▼
  trace 存根（user/usys.S）
    │ li a7, 22                        调用号 22 → a7
    │ ecall
    ▼
  ── 硬件陷入：U → S ──
    │ sepc ← ecall 的地址；scause ← 8；PC ← stvec(uservec)
    ▼
  uservec（kernel/trampoline.S）
    │ 保存 a0–a7 到 trapframe；切内核页表与内核栈
    ▼
  usertrap（kernel/trap.c）
    │ scause == 8 → epc += 4 → 调用 syscall()
    ▼
  syscall（kernel/syscall.c）
    │ num = trapframe->a7 == 22
    │ 边界检查 + 空表项检查
    │ syscalls[22]() ─────────────────► sys_trace（kernel/sysproc.c）
    │                                     │ argint(0) → trapframe->a0 == 32
    │                                     │ 完成工作；return 0
    │ ◄───────────────────────────────────┘
    │ trapframe->a0 ← 0                  返回值就位
    ▼
  usertrap 返回 → usertrapret / userret（trap.c / trampoline.S）
    │ 恢复 trapframe 中的寄存器；sret
    ▼
  [用户态]
    │ trace() 返回 0（a0）
    ▼
  用户程序继续执行
──────────────────────────────────────────────

  一句话：存根负责“送号 22”，syscall() 负责“按号查表”，
         sys_trace 负责“办事”，trap 返回负责“把结果带回 a0”。
```

>简易版
```
1. 用户：trace(32)                    a0 = 32
2. 存根：li a7, 22; ecall              a7 = 22，a0 = 32
3. 硬件：U→S，scause=8，PC=uservec
4. uservec：把 a0..a7 存进 trapframe，切内核页表/内核栈
5. usertrap：scause==8 → epc += 4 → syscall()
6. syscall()：num = trapframe->a7 = 22
              syscalls[22]()  →  sys_trace()
7. sys_trace()：argint(0) 读 trapframe->a0 = 32，干活，return 0
8. syscall()：trapframe->a0 = 0
9. usertrapret + sret：恢复现场，回到用户态
10. 用户：trace() 返回 0（a0 里）
```


### 各部分的角色与职责

| 角色 | 代码位置 | 职责 |
| ---- | -------- | ---- |
| 存根 trace | user/usys.S | 放号22、ecall |
| 分发器 syscall() | kernel/syscall.c | 读 a7、查表、调用、写 a0 |
| 接线表 syscalls[] | kernel/syscall.c | 22 → sys_trace |
| 处理函数 sys_trace() | kernel/sysproc.c | 读参数、干活、return |
| 返回路径 usertrapret | kernel/trap.c | 恢复现场、sret |

## 几个重要内核态函数的代码拆解（为后续实现提供参考）
```c
// Fetch the uint64 at addr from the current process.
int
fetchaddr(uint64 addr, uint64 *ip)
{
  struct proc *p = myproc();
  if(addr >= p->sz || addr+sizeof(uint64) > p->sz)
    return -1;
  if(copyin(p->pagetable, (char *)ip, addr, sizeof(*ip)) != 0)
    return -1;
  return 0;
}

// Fetch the nul-terminated string at addr from the current process.
// Returns length of string, not including nul, or -1 for error.
int
fetchstr(uint64 addr, char *buf, int max)
{
  struct proc *p = myproc();
  int err = copyinstr(p->pagetable, buf, addr, max);
  if(err < 0)
    return err;
  return strlen(buf);
}

static uint64
argraw(int n)
{
  struct proc *p = myproc();
  switch (n) {
  case 0:
    return p->trapframe->a0;
  case 1:
    return p->trapframe->a1;
  case 2:
    return p->trapframe->a2;
  case 3:
    return p->trapframe->a3;
  case 4:
    return p->trapframe->a4;
  case 5:
    return p->trapframe->a5;
  }
  panic("argraw");
  return -1;
}

// Fetch the nth 32-bit system call argument.
int
argint(int n, int *ip)
{
  *ip = argraw(n);
  return 0;
}

// Retrieve an argument as a pointer.
// Doesn't check for legality, since
// copyin/copyout will do that.
int
argaddr(int n, uint64 *ip)
{
  *ip = argraw(n);
  return 0;
}

// Fetch the nth word-sized system call argument as a null-terminated string.
// Copies into buf, at most max.
// Returns string length if OK (including nul), -1 if error.
int
argstr(int n, char *buf, int max)
{
  uint64 addr;
  if(argaddr(n, &addr) < 0)
    return -1;
  return fetchstr(addr, buf, max);
}
```

- 函数及其主要作用

| 函数 | 主要作用 | 代码示例 | 特点 |
|---|---|---|---|
| `myproc()` | 获取当前正在运行的进程 | `struct proc *p = myproc();` | 返回当前进程的 `struct proc` 结构体指针 |
| `argraw(n)` | 获取第 n 个系统调用参数的原始值 | `uint64 x = argraw(0);` | 从当前进程的 trapframe 中读取 `a0`～`a5` |
| `argint(n, ip)` | 获取第 n 个整数参数 | `argint(0, &mask);` | 调用 `argraw()`，将参数值赋给 `*ip` |
| `argaddr(n, ip)` | 获取第 n 个地址参数 | `argaddr(0, &addr);` | 只获取用户虚拟地址，不检查地址是否合法 |
| `fetchaddr(addr, ip)` | 从用户地址读取一个 `uint64` | `fetchaddr(addr, &value);` | 检查地址范围，再通过 `copyin()` 从用户内存复制数据 |
| `fetchstr(addr, buf, max)` | 从用户地址读取字符串 | `fetchstr(addr, buf, sizeof(buf));` | 通过 `copyinstr()` 复制字符串，返回字符串长度（不包括 `\0`） |
| `argstr(n, buf, max)` | 获取第 n 个字符串参数 | `argstr(0, buf, sizeof(buf));` | 组合 `argaddr()` 和 `fetchstr()`，先获取地址，再读取字符串 |


- 调用关系
```
argint() ──> argraw()

argaddr() ──> argraw()

argstr() ──> argaddr() ──> argraw()
          └─> fetchstr() ──> copyinstr()

fetchaddr() ──> copyin()
```

- 易错的点

| 我的疑惑 | 正确理解 | 解释 |
|---|---|---|
| 为什么 RISC-V 系统调用约定中没有 `a6`？ | RISC-V 有 `a0`～`a7` 共 8 个参数寄存器，但 xv6 使用 `a0`～`a5` 传递系统调用参数，`a7` 存放系统调用编号。 | `a6` 在 xv6 的系统调用约定中没有用于传递参数，因此 `argraw()` 只处理 `a0`～`a5`。这不代表 RISC-V 没有 `a6`。 |
| `panic("argraw")` 是什么意思？ | 报告内核发生了严重错误，错误位置是 `argraw`。 | 当传入的参数编号不是 `0`～`5` 时，就会执行 `panic()`。正常情况下不会继续执行后面的 `return -1`。 |
| `myproc()` 是什么？ | 获取当前 CPU 上正在运行的进程对应的 `struct proc` 指针。 | `struct proc *p = myproc();` 表示获取当前进程的结构体地址，并保存到指针 `p` 中。 |
| `struct proc` 中有什么？ | 它是 xv6 用来管理进程信息的结构体。 | 常见成员包括 `pid`（进程 ID）、`state`（进程状态）、`parent`（父进程）、`sz`（用户地址空间大小）、`pagetable`（用户页表）、`trapframe`（用户态寄存器保存区域）、`context`（内核上下文）、`ofile[]`（打开的文件）等。 |
| `p->sz` 是什么意思？ | 当前进程用户地址空间的大小。 | 假设 `p->sz = 1000`，那么用户地址空间的有效范围是 `[0, 1000)`。 |
| 为什么检查 `addr >= p->sz`？ | 检查起始地址是否已经越界。 | 如果 `addr` 等于或大于用户地址空间大小，那么起始地址本身就不合法。 |
| 为什么检查 `addr + sizeof(uint64) > p->sz`？ | 检查从 `addr` 开始读取的整个 8 字节是否越界。 | 即使起始地址合法，读取完整的 8 字节也可能超出用户地址空间。 |
| 为什么不只写 `addr + sizeof(uint64) > p->sz`？ | 还需要考虑无符号整数加法溢出。 | 当 `addr` 非常大时，加法可能发生回绕，因此先检查 `addr >= p->sz` 更稳妥。 |


## fork 函数的拆解（后续要修改并实现 sys_trace 的其中一个函数）
### 函数原代码
```c
// Create a new process, copying the parent.
// Sets up child kernel stack to return as if from fork() system call.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy user memory from parent to child.
  if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  np->sz = p->sz;

  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);

  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;

  // increment reference counts on open file descriptors.
  for(i = 0; i < NOFILE; i++)
    if(p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);

  safestrcpy(np->name, p->name, sizeof(p->name));

  pid = np->pid;

  release(&np->lock);

  acquire(&wait_lock);
  np->parent = p;
  release(&wait_lock);

  acquire(&np->lock);
  np->state = RUNNABLE;
  release(&np->lock);

  return pid;
}
```

### 各部分功能拆解

| 执行顺序 | 代码或操作 | 主要作用 |
| ---- | ---- | ---- |
| 1 | `myproc()` | 获取当前进程，也就是父进程 |
| 2 | `allocproc()` | 分配并初始化子进程的基本结构,为一个新进程分配并初始化必要的内核资源。 |
| 3 | `uvmcopy()` | 将父进程的用户内存内容复制到子进程的用户地址空间中 |
| 4 | `np->sz = p->sz` | 设置子进程的用户地址空间大小 |
| 5 | `复制 trapframe` | 复制父进程保存的用户寄存器状态 |
| 6 | `np->trapframe->a0 = 0` | 设置子进程中 fork() 的返回值为 0 |
| 7 | `filedup()、idup()` | 继承父进程打开的文件和当前工作目录 |
| 8 | `safestrcpy()` | 复制父进程的进程名称 |
| 9 | `设置 np->parent` | 建立父子进程关系 |
| 10 | `设置 np->state = RUNNABLE` | 将子进程设置为可运行状态 |
| 11 | `return pid` | 父进程获得子进程的 PID |


### 易错点
>特别注意：filedup() 并不是重新打开一次文件。它主要是增加已有 struct file 对象的引用计数，然后返回同一个文件对象指针。因此，父子进程对应的文件描述符**指向同一个打开文件对象。这意味着它们共享该打开文件对象中的状态，例如文件偏移量。**

>`np->cwd = idup(p->cwd);`这里的 cwd 是 Current Working Directory，即当前工作目录。例如：`cd /home/user` 此时进程的当前工作目录就是 /home/user。**p->cwd 保存父进程当前工作目录对应的 inode 指针。**idup() 的作用是**增加 inode 的引用计数，并返回该 inode 指针。**因此：
`np->cwd = idup(p->cwd);` 表示子进程继承父进程的当前工作目录。这里同样**不是重新打开目录，而是增加已有 inode 的引用计数。**

## 修改 sysproc.c 函数
```c
uint64
sys_trace(void)  //这个函数主要实现 mask 的值的获取，为后续判断是否要 trace 作准备
{
  int mask;
  
  if(argint(0,&mask)<0) //吊用 argint 函数获得存在 a0 处的 maak 的值
  {
    return -1;
  }

  struct proc *p = myproc(); // 把当前进程的信息存入 p
  p->trace_mask=mask; // 把刚刚拿到的 mask 值赋给 p->trace_mask

  return 0;
  
}
```

## 修改 proc.c 函数
```c
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *p = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy user memory from parent to child.
  if(uvmcopy(p->pagetable, np->pagetable, p->sz) < 0){
    freeproc(np);
    release(&np->lock);
    return -1;
  }
  np->sz = p->sz;
  np->trace_mask=p->trace_mask;  // 新加入的一行，在 fork 的时候把父进程的 trace_mask 传给 子进程


  // copy saved user registers.
  *(np->trapframe) = *(p->trapframe);
  
  // Cause fork to return 0 in the child.
  np->trapframe->a0 = 0;

  // increment reference counts on open file descriptors.
  for(i = 0; i < NOFILE; i++)  // 子进程复制父进程所有已打开的文件描述符，父子共享同一个打开文件对象，filedup 增加引用计数。
    if(p->ofile[i])
      np->ofile[i] = filedup(p->ofile[i]);
  np->cwd = idup(p->cwd);   // 子进程继承父进程的当前工作目录，idup 增加目录 inode 引用计数。这样父子进程各自退出/关闭资源时，
                            // 引用计数能正确管理生命周期，避免提前释放和悬空指针。

  safestrcpy(np->name, p->name, sizeof(p->name));

  pid = np->pid;

  release(&np->lock);

  acquire(&wait_lock);
  np->parent = p;
  release(&wait_lock);

  acquire(&np->lock);
  np->state = RUNNABLE;
  release(&np->lock);

  return pid;
}
```


## 修改 syscall.c 函数
### 用指定初始化器初始化数组，实现函数调用编号与函数名称之间的对应
```c
static char *syscall_names[] = {
    [SYS_fork]  = "fork",
    [SYS_exit]  = "exit",
    [SYS_wait]  = "wait",
    [SYS_pipe]  = "pipe",
    [SYS_read]  = "read",
    [SYS_kill]  = "kill",
    [SYS_exec]  = "exec",
    [SYS_write] = "write",
    [SYS_trace] = "trace",
};
```

>这里使用了 C 语言的指定初始化器（Designated Initializer）。

例如：

```C
[SYS_read] = "read"

假设 SYS_read = 5，就相当于：

syscall_names[5] = "read";

这样，你在 syscall() 中获得：

num = p->trapframe->a7;

之后，就可以通过：

syscall_names[num]

获取对应的系统调用名称。
```

- 这种写法的优点
1. 不需要手动按照编号排列数组。

2. 即使系统调用编号不连续，也能正确对应。

3. 修改系统调用编号时，只要宏定义正确，数组映射也会跟着变化。

4. 代码可读性更好。


###  修改 syscall 函数
```c
void
syscall(void)
{
  int num;
  struct proc *p = myproc(); //获得当前的进程

  
  num = p->trapframe->a7;   //获取用户态 a7 寄存器在 trapframe 中的保存副本。它代表当前系统调用的编号。
  if(num > 0 && num < NELEM(syscalls) && syscalls[num]) {
    p->trapframe->a0 = syscalls[num]();  // 获得当前正在调用的函数
    
    if(p->trace_mask&(1<<num))
    {
      printf("%d: syscall %s -> %d \n",p->pid,syscall_names[num],p->trapframe->a0);  //如果当前正在调用的函数与 trace_mask 
                                                                                     //对应要追踪的函数相同就输出  
    }

  } else {
    printf("%d %s: unknown sys call %d\n",
            p->pid, p->name, num);
    p->trapframe->a0 = -1;
  }

  
}
```

## 心得体会
第一次接触这种内核态与用户态交互的函数，了解了 `xv6 系统调用工作流` ，知道了程序是如何从用户态陷入内核态的，感觉整个过程一环扣一环，逻辑非常的严密（就是步骤有点复杂）。希望后面做完 `sysinfo lab` 有更深的体会。



