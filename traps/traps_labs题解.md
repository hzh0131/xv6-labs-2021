# traps_labs 题解

## 目录

- [Backtrace](#backtrace)
  - [Lab 原文翻译](#lab-原文翻译)
    - [实验介绍](#实验介绍)
    - [实验提示](#实验提示)
  - [这个 Lab 实际上要实现什么？](#这个-lab-实际上要实现什么)
  - [最终需要达到什么效果？](#最终需要达到什么效果)
  - [一些前置的知识](#一些前置的知识)
  - [解题思路](#解题思路)
    - [实现 backtrace()](#实现-backtrace)
    - [在 sys_sleep 中调用 backtrace()](#在-sys_sleep-中调用-backtrace)
    - [在 panic 中调用 backtrace()](#在-panic-中调用-backtrace)
  - [总结与心得](#总结与心得)

- [Alarm](#alarm)
  - [原文翻译](#原文翻译)
    - [实验介绍](#实验介绍-1)
    - [实验要求](#实验要求)
    - [实验测试](#实验测试)
  - [这个 Lab 究竟要实现什么？](#这个-lab-究竟要实现什么)
  - [一些前置的知识](#一些前置的知识-1)
  - [解题思路](#解题思路-1)
    - [sigalarm 函数与 sys_sigreturn 函数的声明](#sigalarm-函数与-sys_sigreturn-函数的声明)
    - [主要参数的设置](#主要参数的设置)
    - [sys_sigalarm 函数的实现](#sys_sigalarm-函数的实现)
    - [执行用户希望在触发 alarm 时执行的函数](#执行用户希望在触发-alarm-时执行的函数)
    - [usertrap 函数的实现](#usertrap-函数的实现)
    - [sys_sigreturn 函数的实现](#sys_sigreturn-函数的实现)
  - [曾经踩过的坑以及我觉得比较难理解的点](#曾经踩过的坑以及我觉得比较难理解的点)
    - [等两个 tick，和用掉两个 tick，有什么区别？](#1-等两个-tick和用掉两个-tick有什么区别)
    - [fn 到底是干什么的？](#2-fn-到底是干什么的)
  - [总结与心得](#总结与心得-1)

---



## Backtrace
### Lab 原文翻译

Backtrace（函数调用栈回溯）

#### 实验介绍
在调试程序时，回溯（backtrace） 通常非常有用。它能够列出发生错误的位置上方的函数调用链，也就是当前程序执行过程中，哪些函数依次调用了当前函数。

你需要在 kernel/printf.c 中实现一个名为 backtrace() 的函数。

然后，在 sys_sleep 函数中插入对 backtrace() 的调用，接着运行 bttest 程序。bttest 会调用 sys_sleep。

你的输出应该类似于：
backtrace: 0x0000000080002cda 0x0000000080002bb6 0x0000000080002898


运行完 bttest 后，退出 QEMU。

接下来，在终端中执行 addr2line 命令。注意，你得到的地址可能与示例略有不同。
addr2line -e kernel/kernel


或者：
riscv64-unknown-elf-addr2line -e kernel/kernel


然后将刚才输出的地址复制粘贴进去，例如：
```c
$ addr2line -e kernel/kernel
0x0000000080002de2
0x0000000080002f4a
0x0000000080002bfc
Ctrl-D
```

你应该会看到类似下面的输出：
```c
kernel/sysproc.c:74
kernel/syscall.c:224
kernel/trap.c:85
```

这些信息表示：通过地址转换工具，我们可以将程序中的内存地址转换成对应的源代码文件及其行号，从而知道函数调用链具体经过了哪些位置。

编译器会在每个栈帧（Stack Frame）中保存一个帧指针（Frame Pointer），该指针保存着调用者栈帧的帧指针地址。

backtrace() 函数应该利用这些帧指针，沿着调用链向上遍历，并打印每个栈帧中保存的返回地址。

#### 实验提示
1. 添加函数声明

在 kernel/defs.h 中添加 backtrace 函数的声明，这样你就可以在 sys_sleep 中调用它。

2. 获取当前帧指针

GCC 编译器会将当前正在执行的函数的帧指针保存在寄存器 s0 中。

在 kernel/riscv.h 中添加以下函数：
static inline uint64 r_fp() {
    uint64 x;
    asm volatile("mv %0, s0" : "=r" (x) );
    return x;
}


然后在 backtrace() 中调用这个函数，以读取当前帧指针。

这个函数使用了内联汇编（Inline Assembly），从寄存器 s0 中读取数据。

3. 理解栈帧结构

参考实验提供的课程讲义中的栈帧布局图：
![alt text](image-5.png)

需要注意：
- 返回地址（Return Address）相对于栈帧指针的固定偏移量为 -8。
- 保存的帧指针（Saved Frame Pointer）相对于栈帧指针的固定偏移量为 -16。
  
4. 确定栈帧遍历的终止条件

xv6 会为每个内核栈分配一个页面（Page），并且每个内核栈都位于按页对齐的地址处。

你可以使用以下两个宏计算栈页面的顶部和底部地址：


PGROUNDDOWN(fp)

PGROUNDUP(fp)


这两个宏定义在 kernel/riscv.h 中。

这些地址信息可以帮助 backtrace() 判断何时终止循环遍历。

5. 在 panic 中调用 backtrace

当你的 backtrace() 函数正常工作后，还需要在 kernel/printf.c 中的 panic 函数里调用它。

这样，当内核发生 Panic（内核崩溃）时，就可以自动打印内核的函数调用栈，帮助开发者进行错误定位。


### 这个 Lab 实际上要实现什么？
简单来说，这个实验要求你为 xv6 内核增加一项函数调用栈回溯功能。

| 任务 | 具体要求 | 目的 |
| :--- | :--- | :--- |
| **任务一** | 实现 `backtrace()` | 获取并打印当前函数调用链 |
| **任务二** | 在 `sys_sleep` 中调用 `backtrace()` | 通过 `bttest` 测试回溯功能 |
| **任务三** | 在 `panic` 中调用 `backtrace()` | 内核发生崩溃时自动输出调用栈 |
|         |                             |                |


>其中，最核心的是任务一。

### 最终需要达到什么效果？

假设内核中的函数调用关系如下：

```c
trap()

最初进入的函数

syscall()

调用系统调用处理函数

sys_sleep()

调用 backtrace()

backtrace()

输出当前函数调用链


当 backtrace() 执行时，你需要让它能够找到当前函数之前的调用记录，并打印出对应的返回地址。

最终，你应该能够看到类似这样的输出：
backtrace: 0x0000000080002cda 0x0000000080002bb6 0x0000000080002898


再通过 addr2line 将这些地址转换成源代码位置，例如：
kernel/sysproc.c:74
kernel/syscall.c:224
kernel/trap.c:85
```

这样就能知道当前函数是如何一步步被调用的。

>这个实验的核心目标：理解 RISC-V 函数栈帧的组织方式，并利用帧指针实现内核函数调用链的回溯。

**注意，这个实验不仅是让你打印几个地址，更重要的是让你理解：函数调用时，返回地址和上一层帧指针是如何保存在栈中的，以及内核如何利用这些信息还原函数调用关系。**


### 一些前置的知识

>xv-6 中栈帧的结构与 x86-64 栈帧结构的对比


![alt text](image-4.png)


### 解题思路


#### 实现 backtrace()


>对于这个函数的实现，我感觉并不算特别难，只要能理解官方的提示以及对页面，栈帧有正确的理解应该就不难做出来


##### 声明

```c
void            backtrace(void);
```


因为这个函数主要功能是输出数据，并不涉及要返回值，所以函数类型我直接用了 void 。而对于参数而言这个函数也并不需要额外的参数，因为其内部会直接调用题目已经提前给出的 `r_fp()` 来获取当前栈帧的 `fp`，因此参数我也填的是 void。


##### 遍历调用链并保存遍历到的函数的返回地址


这个部分是整个函数的核心，因为后面需要把遍历到的函数的返回地址输出出来。

1. fp 值的获取与运用
根据已知信息以及前置知识，栈帧的 fp 是保存在 s0 寄存器里面的，题目已经给出通过 s0 获取 fp 的函数（实现方式是 **内联汇编** ）这里直接调用即可。那么我们拿到这个 fp 值之后如何去获取上一个调用栈帧的返回地址以及上一个栈帧的 fp 呢？--题目也已经给出：

- 返回地址是    $$ fp-8 字节 $$

- 而上一个栈帧的 fp 值则是 $$ fp-16 字节 $$

*注：因为我的想法是在函数最后一次性输出所有返回地址，所以我这里定义了一个 `uint64` 类型的数组来临时存放所有的返回地址，当然如果你想每次处理到一个返回地址就把它输出出来也是可以的，这样就不需要像我一样定义一个数组。*

2. 地址的计算
因为要计算地址，那么就到了 C 语言中不得不品的一环--类型转换与指针数值运算。

这里我一开始是写成了 `retaddr[i]=*((char*)fp-8);` 从数值上说这个算式是没有问题的，因为它确实可以访问 fp 下移8字节的地址，但是有一个问题就是这个算式解引用之后得到的是一个 char 类型的数，只有1字节！这显然不符合指针所占内存大小（即使后面存进 retaddr 会进行类型转化也只是把高位用0补齐，实际存的数据还是只有低 8 位，这就导致解引用之后得到的返回地址不完整）。

因此，我们需要换种转换方式 `retaddr[i]=*((uint64*)(fp-8))` 这样写原理是差不多的，不过因为把结果强制转换为了 `uint64` 类型，所以最后就可以拿到完整的返回地址。（8字节）

3. 循环边界控制
由内存的知识我们可以知道，调用者栈帧一般会位于被调用者栈帧的上方，因此理论上来说我们只需要通过题目提示的 `PGROUNDUP(fp);` 把页面顶部 `upadddr` 算出并且判断 `fp 是否小于 upadddr` 就可以确定是否已经遍历到了程序的开头（因为程序开始的代码一般位于页面上方）。不过，这里为了防止 fp 因为异常跑去了别的页面，所以我还是加了 `fp>=downaddr` 的判断。（这里不是必须的）

弄清楚了循环边界之后编写循环就非常简单了，我的代码实现如下:

```c
    while(fp<upadddr && fp>=downaddr) //fp>downaddr可以不加
    {
        retaddr[i]=*((uint64*)(fp-8));
        fp=*((uint64*)(fp-16));
        i++;

    }
```  

##### 返回地址的输出

比较简单，按照题目要求写即可，我直接把代码贴出来了：

```c
  printf("backtrace:\n");
  for(int j=0;j<i;j++)
  {
    printf("%p\n",retaddr[j]);
  }
  printf("\n");
  return ;
```


>不过这里还是想吐槽一下题目一个有点炒蛋的设计，题目一开始写了"你的输出应该类似于：`backtrace: 0x0000000080002cda 0x0000000080002bb6 0x0000000080002898`" ，导致我一开始按照它的参考输出来写时即使单独测试 sys_sleep() 调用、bttest 运行、三层函数的返回地址解析，均已成功，却一直过不了 make grade。后面问了 ai 才知道要分开几行来输出。（搞得我浪费了一些时间，雷霆小怒）


#### 在 `sys_sleep` 中调用 `backtrace()`
直接加一个调用即可，我这里加在了 `acquire(&tickslock);` 前面，这样可以避免在持有 tickslock 时执行额外的打印操作，减少不必要的锁持有时间。

#### 在 `panic` 中调用 `backtrace()`
也是直接加调用即可，我加在了 `printf("panic: ");  printf(s);  printf("\n");` 这三句后面，这样符合发生错误时的输出规范：先输出错误原因再显示调用链。

### 总结与心得
这个小 lab 总体来说不难，不过还是可以挺好的加深对虚拟地址、页表、程序调用等知识的理解。



## Alarm
### 原文翻译

Alarm（闹钟机制）—— Hard


#### 实验介绍
在本实验中，你将为 xv6 添加一项新功能，使得进程在使用 CPU 时间的过程中，能够周期性地收到提醒。

这项功能可能适用于以下场景：
- 对于计算密集型进程，可以用来限制自身消耗的 CPU 时间。
- 对于需要持续进行计算的进程，可以在计算过程中周期性地执行某些其他操作。
更广泛地来说，你将实现一种原始的用户级中断／异常处理机制（User-level Interrupt/Fault Handlers）。

例如，你也可以使用类似的机制，让应用程序自行处理缺页异常（Page Fault）。

如果你的实现能够通过 alarmtest 和 usertests，那么就说明你的实验完成了。

#### 实验要求
你需要添加一个新的系统调用 sigalarm(interval, handler)。

如果一个应用程序调用了 sigalarm(n, fn)，那么该程序每消耗 n 个 tick 的 CPU 时间，内核就应该使应用程序执行一次函数 fn。

当 fn 执行结束后，应用程序应该从之前被中断的位置继续执行。

tick 是 xv6 中一个相对人为定义的时间单位，它的长度取决于硬件定时器产生中断的频率。

如果应用程序调用了 sigalarm(0, 0)，那么内核应该停止为该进程产生周期性的闹钟提醒。


#### 实验测试
你可以在 xv6 仓库中找到一个名为 user/alarmtest.c 的文件。将其添加到 Makefile 中。在你添加 sigalarm 和 sigreturn 两个系统调用之前，该程序还无法正确编译。

>在 alarmtest 的 test0 测试中，程序调用了 sigalarm(2, periodic)，要求内核每隔两个 tick 的 CPU 时间强制执行一次 periodic() 函数，随后程序会进行一段时间的忙循环。

你可以在 user/alarmtest.asm 中查看 alarmtest 的汇编代码，这可能会对调试有所帮助。

当 alarmtest 产生类似以下的输出，并且 usertests 也能够正常运行时，就说明你的实现是正确的。

```
$ alarmtest
test0 start
........alarm!
test0 passed
test1 start
...alarm!
..alarm!
...alarm!
..alarm!
...alarm!
..alarm!
...alarm!
..alarm!
...alarm!
..alarm!
test1 passed
test2 start
................alarm!
test2 passed

$ usertests
...
ALL TESTS PASSED
$
```

完成实验后，你可能会发现整个实验只需要编写少量代码，但是要正确实现这些功能可能并不容易。

我们将使用原始仓库中的 alarmtest.c 对你的代码进行测试。

你可以在调试过程中修改 alarmtest.c，但最终必须确保原始版本的测试程序能够通过所有测试。


>test0：调用处理函数
test0: invoke handler

首先，你需要修改内核，使其能够跳转到用户空间中的闹钟处理函数，从而使 test0 打印出：
alarm!

目前暂时不需要考虑打印出 alarm! 之后会发生什么。

即使程序在打印出 alarm! 之后立即崩溃，在当前阶段也是可以接受的。

只要 alarmtest 能够成功打印出 alarm!，就说明这一阶段的初步目标已经完成。
原文中涉及具体代码修改和实现思路的 Hints 部分暂时省略。

>test1/test2：恢复被中断的程序
test1/test2(): resume interrupted code

在完成上一阶段之后，你很可能会遇到以下情况：
- alarmtest 在 test0 或 test1 打印出 alarm! 之后发生崩溃。
- alarmtest 最终打印出 test1 failed。
- alarmtest 在没有打印出 test1 passed 的情况下直接退出。

为了解决这些问题，你必须满足以下要求。
1. 恢复程序原来的执行位置
当闹钟处理函数执行完毕后，程序的控制权必须返回到原本被定时器中断打断的那条指令所在的位置。
2. 恢复寄存器状态
你必须确保寄存器中的内容能够恢复到中断发生时的状态。

这样，用户程序才能够在闹钟处理结束后继续正常执行，不受到此次闹钟处理的干扰。

3.重新启动闹钟计数
每次闹钟触发之后，都应该重新启动闹钟计数，使得处理函数能够被周期性地调用。


4.实现 sigreturn 系统调用
实验已经为你做出了一项设计决定。

用户空间中的闹钟处理函数在完成自身任务之后，必须调用 sigreturn 系统调用。

你可以查看 alarmtest.c 中的 periodic 函数作为参考。

这使得用户程序能够在完成闹钟处理之后，正确地恢复到原来的执行状态。


5防止处理函数重入（Re-entrant） 
如果一个闹钟处理函数尚未执行完毕，那么即使下一次闹钟的触发时间已经到达，内核也不应该再次调用该处理函数。


test2 将会专门测试这一点。

**当你成功通过 test0、test1 和 test2 之后，运行 usertests，确保你的修改没有破坏内核中的其他功能。**


### 这个 Lab 究竟要实现什么？
简单来说，你需要让一个正在运行的用户程序，能够每隔一定的 CPU 时间，暂停自己当前正在执行的任务，转而执行一个自己事先指定的函数，执行完毕之后再无缝地回到原来的任务中。

举个例子。

假设有一个用户程序正在进行大量的数学计算，同时它希望每消耗两个 tick 的 CPU 时间，就打印一次 alarm!。

那么程序的执行过程应该如下图所示。

![alt text](image-6.png)

**在整个过程中，原来的计算任务应当能够正确地继续执行，不会因为闹钟的触发而导致计算结果出现错误。**


### 一些前置的知识

| 文件 | 职责 |
| :--- | :--- |
| `kernel/sysproc.c` | 实现与进程相关的系统调用 |
| `kernel/proc.c` | 负责进程的创建、初始化、调度和销毁等 |
| `kernel/proc.h` | 定义进程结构体及相关数据结构 |
| `kernel/syscall.c` | 负责系统调用的分发与参数获取 |
| `kernel/syscall.h` | 定义系统调用号 |
| `user/user.h` | 声明用户态系统调用接口 |
| `user/usys.pl` | 生成用户态系统调用的汇编入口 |


回顾一下之前学习的第四章 Trap 机制，xv6 已经具备以下功能：

| 函数 | 所在文件 | 作用 |
| :--- | :--- | :--- |
| `timerinit()` | `kernel/start.c` | 初始化硬件定时器 |
| `timervec` | `kernel/kernelvec.S` | 在机器模式下处理定时器中断，并触发软件中断 |
| `usertrap()` | `kernel/trap.c` | 处理来自用户态的 Trap |
| `kerneltrap()` | `kernel/trap.c` | 处理来自内核态的 Trap |
| `devintr()` | `kernel/trap.c` | 判断并处理设备中断 |
| `clockintr()` | `kernel/trap.c` | 更新系统全局时钟计数，并唤醒相关进程 |


是否加锁的原则：不论是同一个进程还是并发进程，只要多个执行流可能并发访问同一份数据，并且至少有一个执行流会修改该数据，就需要考虑同步保护机制。

eg:


![alt text](image-7.png)


### 解题思路

>正如这个 lab 的题目中所说，这个 lab 的代码量并不大，但是要完全弄清楚这个 lab 背后所有的机制并不是一件很简单的事情，所以这里我会先把我的解题思路以及一部分代码实现贴出来，之后我会附上我**曾经踩过的坑**以及我觉得**比较难理解的点**。

####  sigalarm 函数与 sys_sigreturn 函数的声明

一开始，我想把我的 sys_sigalarm 函数以及 sys_sigreturn 函数写在 proc.c 里面，但是看了我前置知识的那张功能分布表就知道 `kernel/proc.c` 主要**负责进程的创建、初始化、调度和销毁**等，所以这个关于 调试的函数并不应该放在这里，而是应该放在负责**实现与进程相关的系统调用**的 `kernel/sysproc.c`	里面。声明依旧模范前面的函数即可（这个 `sysproc.c` 文件当中大部分函数都是 uint64 类型，这样可以通过返回值判断函数是否成功执行，而参数也大部分是 void 因为会在函数的内部调用特殊的 `argint` 等函数来获取从用户态中传入的数据）

因此，具体的声明如下:

```c
uint64
sys_sigalarm(void)

uint64
sys_sigreturn(void)
```

当然，在这个 .c 文件中写完之后不要忘了:
- 在 Makefile 中加入 `$U/_alarmtest\`（用于测试）
- 在 syscall.h 中加上调用号
- 在 syscall.c 中加入 `extern uint64 sys_sigalarm(void); extern uint64 sys_sigreturn(void);`  和 
`[SYS_sigalarm] sys_sigalarm, [SYS_sigreturn] sys_sigreturn,`
- 在 usys.pl 中写上 `entry("sigalarm"); entry("sigreturn");` 
- 在 user.h 中加入声明（`int sigalarm(int, void (*handler)()); int sigreturn(void);`，注意这里是用户态函数的声明，这个声明与内核态的 sys_sigalarm 函数声明有所不同，后文会提到）

>有一说一，其实这个配置声明的过程挺麻烦的，因为比较容易遗漏文件，但也正是在这个过程当中我对操作系统的隔离性，安全性有了更好的理解，同时也更能体会到那种“牵一发而动全身”的感觉


#### 主要参数的设置
1. 为了存放用户态传入的关于实现 alarm 功能的时间间隔以及需要实现 alarm 功能的函数，我在 proc.h 的 proc 结构体中加了 `uint64 funcaddr; 和  int tickgap;`

2. 有了 ` int tickgap;` 当然就要 `int tickcount;` 来统计当前函数经过的 tick 的个数来判断是否需要进行 alarm

3. 因为触发 alarm 之后会调用别的内核态函数，所以为了保存触发 alarm 之前还没有运行完的函数现场，我又加了一个 `struct trapframe alarm_trapframe;` （这里不用结构体指针是因为结构体进行赋值操作更方便，而且这里并不需要进行内存申请的操作所以就没有用结构体指针）
 
4. `int is_alarming;` 非常有用！！！这个参数可以防止某个函数在执行 alarm 操作时受到干扰，并且防止同一个进程中设置多个 alarm 监控的函数。

5. 设置完参数要在 `trap.c 的 allocproc ` 函数进行初始化，我的代码实现如下：
```c
  p->tickgap=0;
  p->tickcount=0;
  p->is_alarming=0; //0表示不在 alarm 状态
```  


#### sys_sigalarm 函数的实现

依据上面的内容，我们知道这里要先通过 `argint` 以及 `argaddr` 函数获得具体的参数
```c
  int tickgap;
  uint64 funcaddr;

  
  if(argint(0,&tickgap)<0)
  {
    return -1;
  }

  if(argaddr(1,&funcaddr)<0)
  {
    return -1;
  }
```

之后要做的其实也很简单，就是把这些拿到的参数以及已经初始化的待会要用的参数存到当前进程的结构体里面

```c
  struct proc* p=myproc();
  
  p->tickgap=tickgap;
  p->funcaddr=funcaddr;
  p->tickcount=0;
  
  return 0;
```  


#### 执行用户希望在触发 alarm 时执行的函数
>在写 usertrap 函数之前，先把这个函数中一个比较重要的实现讲一下

1. 先复习一下函数指针的知识：

假设有一个函数：
```c
void hello(void)
{
    printf("Hello World!\n");
}
```

我们可以定义一个函数指针来保存它的地址：
```c
void (*func)(void) = hello;

然后通过函数指针调用它：
func();

或者：
(*func)();

这两种写法是等价的。

如果你已经将函数地址保存在一个 uint64 类型的变量中，在 xv6 的 RISC-V 环境下，也可以通过类型转换将其转换为函数指针：
void (*func)(void) = (void (*)(void))funcaddr;
func();
```

这也就解释了为什么用户态函数 `int sigalarm(int, void (*handler)())`，要这样声明，因为用户态**传入的希望在触发 alarm 时执行的函数**的方式其实是一个传入一个函数指针而不是一个简单的地址（传入时可以直接写函数名，比如 `periodic`）。后续会通过 argaddr 函数把这个地址保存下来方便后续调用。

**但是，在本次 Alarm Lab 中，我们不能直接这样做!**

2. 为什么不能直接调用函数指针？
因为当前正在 `usertrap()` 中，CPU 正处于内核态。（虽然叫 usertrap 但实际上 user 的含义是代表这个 trap 是从用户态中传来的），而 `p->funcaddr` 保存的是**用户空间中的虚拟地址**。


| 对比项 | 当前执行环境 | 目标函数执行环境 |
| :--- | :--- | :--- |
| **特权级** | S-mode | U-mode |
| **页表** | 内核页表 | 用户页表 |
| **栈** | 内核栈 | 用户栈 |
| **执行代码** | `usertrap()` | `periodic()` |


直接调用函数指针不会自动切换页表、特权级和栈，因此无法正确执行用户空间中的函数。


3. 那么我们应该怎么操作呢？

回顾代码开头的这一行：
```c
p->trapframe->epc = r_sepc();
```

它保存了用户程序原本应该恢复执行的位置。

再看 `usertrapret()` 中的这一行：
```c
w_sepc(p->trapframe->epc);
```

它将准备返回的用户指令地址写入 sepc。

最后，Trampoline 中执行：
```c
sret
```

CPU 就会从 sepc 指向的位置开始执行用户代码。

因此，只需要在闹钟触发时修改：
`p->trapframe->epc = p->funcaddr;`

就可以让函数在触发 alarm 之后在返回用户态之前设置好新的指令地址，让程序回到用户态之后从新的 sepc 指向的位置开始执行用户代码。

调用机制图如下


```mermaid
flowchart TD
    A["用户程序执行到 0x1234"] --> B["发生时钟中断"]
    B --> C["trapframe->epc = 0x1234"]
    C --> D{"闹钟是否触发？"}
    D -->|否| E["保持 epc = 0x1234"]
    D -->|是| F["修改 epc = funcaddr"]
    E --> G["usertrapret()"]
    F --> G
    G --> H["sepc = trapframe->epc"]
    H --> I["userret 恢复用户执行环境"]
    I --> J["sret"]
    J --> K{"返回地址"}
    K -->|0x1234| L["继续执行原程序"]
    K -->|funcaddr| M["执行 periodic 函数"]

```

>这一部分我在总结的时候还会再解释一下，这里讲的是主要的内容



#### usertrap 函数的实现

1. 判断何时发生 trap

根据题目提示，我们知道在 `which_dev == 2` 发生 timer interrupt 。所以我们只需要修改这一部分的内容即可

2. 判断是否当前程序已经进行了 alarm 的设置以及判断是否能执行相应的操作

由设定我们知道，`tickgap=0` 的时候就是退出 alarm 状态或者未进入 alarm 状态（因为这个变量初始化为0）。而又因为一个进程中不能同时存在多个处于 alarm 状态的函数且当前处于 alarm 状态的函数不能受到其他函数的干扰，因此我们这里就用到了之前设置的标志-- `is_alarming`（只有 is_alarming 为0才能执行后面的操作）。所以这里我们写出了 `if(p->tickgap>0 && p->is_alarming==0)` 的判断。

   
3. 内部实现

- 首先我们很容易写出 `p->tickcount++;` 因为此时发生了 trap（即经过了一个 tick ）。也很容易写出 `if(p->tickcount>=p->tickgap)` 的判断。因为只有 `p->tickcount>=p->tickgap` 才能触发 alarm。
      
- 接下来，根据上面的分析，我们需要防止其他函数干扰，所以要先把 `p->is_alarming=1;` 设置成1 。然后，我们分析可知后续调用新的函数时会对当前函数的调用现场造成破坏，所以我们需要 `p->alarm_trapframe=*(p->trapframe)`。

- 继续，为了让程序返回用户态之后能执行用户希望在触发 alarm 时执行的函数，所以这里我们 `p->trapframe->epc=p->funcaddr;`。

- 最后，` p->tickcount-=p->tickgap;`，因为要重新开始计算 ticks 的数量了。


4. 代码示例

```c
  if(which_dev == 2)
  {  
    
    if(p->tickgap>0 && p->is_alarming==0)
    {
      p->tickcount++;
      if(p->tickcount>=p->tickgap)
      {
        p->is_alarming=1;
        p->alarm_trapframe=*(p->trapframe);
        p->trapframe->epc=p->funcaddr;
        p->tickcount-=p->tickgap;
        
      }
    }

    yield();  //发生 trap 时让当前进程让出 CPU

  }

  
    usertrapret();
```

>到这里可能有人会有疑问，为什么不需要在最后把 `is_alarming` 重新设置为0 ？这是因为此时程序还处于内核态，还不能进行触发 alarm 之后调用相应用户态函数的操作（这里甚至还没有执行返回用户态的 sret ）。如果这里就把 `is_alarming` 的值调回去了，那和没有设置这个变量就没有区别了。真正把这个变量值调回去的是在 `sys_sigreturn` 函数中实现。（后面会具体展开）
    

#### sys_sigreturn 函数的实现

>其实写到这里的时候我已经对整个机制理解的差不多了，写这个函数也是非常的水到渠成。这个函数的主要功能就两个：
1. 恢复函数调用现场
2. 把 `is_alarming 设置为 0`

具体代码如下：

```c
struct proc* p=myproc();
  
  if(!p->is_alarming)
  {
    return -1;
  }

  *(p->trapframe)=p->alarm_trapframe;

  p->is_alarming=0;
  
  return p->trapframe->a0;
```

>不过这里还是有几个需要解释或者注意的问题：
1. 为什么不能直接 return 0？

因为如果直接 return 0 的话这个返回值是会写在 a0 寄存器当中的，这会导致原来已经恢复了的调用现场的 a0 的数据被覆盖掉。所以这里我们写 ` return p->trapframe->a0;`

2. 为什么要到这里才设置 ` p->is_alarming=0;` ？

因为用户程序中的 `periodic()` 本身会主动调用 sigreturn()，也就是说用户在执行完希望在触发 alarm 时执行的函数（periodic）之后会自动调用一次 `sigreturn()`。调用 `sigreturn()` 意味着一次工作流的结束，所以在结束的时候设置 ` p->is_alarming=0;` 是最合适的。之后用户可以选择让该函数继续保持 alarm 状态（不需要改变当前的任何设置）或者让函数结束 alarm 状态（把 p->alarmgap 设置为0即可）

![alt text](image-9.png)



### 曾经踩过的坑以及我觉得比较难理解的点

#### 1. 等两个 tick，和用掉两个 tick，有什么区别？

##### 进程睡了十个 tick，这十个 tick 算谁的？

刚读到“每消耗两个 tick 的 CPU 时间就调用一次处理函数”时，我想的是 `sleep(2)`。可如果两个进程同时注册了闹钟，A 一直在算，B 一直在等输入，难道它们应该同时响吗？

我拿一个间隔为 5 的闹钟重新算了一遍。假设只有一个 CPU，表中只讨论 A 第一次触发之前的情况。

| 这段时间发生了什么 | 经过的 tick 总数 | A 的 `tickcount` |
|---|---:|---:|
| A 在用户态被时钟中断打断两次 | 2 | 2 |
| A 休眠了 10 个 tick | 12 | 2 |
| A 已经就绪，但接下来 5 个 tick 都由别的进程运行 | 17 | 2 |
| A 又在用户态遇到两次时钟中断 | 19 | 4 |
| 第五次打断 A 的用户代码 | 20 | 5，触发后归零 |

这里我又追问了一句，进程休眠时是不是就没有中断了？仔细想想，如果所有进程都在 `sleep`，时钟也跟着停了，那么 `sleep(10)` 靠谁来唤醒？

硬件定时器仍然会向 CPU 发出中断。休眠中的 A 已经让出了 CPU，这次中断可能打断 B，也可能打断内核中的调度器。系统的时间继续向前走，A 自己的闹钟计数保持原值。（注：*在执行用户态的 `periodic()` 函数时计数器也保持不变，这里通过 is_alarming 实现，否则可能会出现一次 alarm 还没有执行完就又要执行下一个 alarm 的情况*）

##### 假如 A 跑了七成时间，偏偏在中断前换成了 B 呢？

这是我对“每个进程都有一块独立秒表”这个说法最不放心的地方。我甚至想过，要不要在每次切换进程的时候都算一遍它跑了多长时间。

举个便于计算的例子。假定相邻时钟中断间隔为 10 ms，忽略切换开销。A 跑了 7 ms 后等待 I/O，B 接着跑了 3 ms。两者都开了闹钟，也都没有在处理上一次提醒。

| 进程 | 实际占用时间 | 这次给闹钟加多少 |
|---|---:|---:|
| A | 7 ms | 0 |
| B | 3 ms | 1 |

这里的 10 ms 只是例子。按我这版代码，关键是响应这次时钟中断时，CPU 正在执行谁的用户代码。B 恰好被打断，这次就记给 B。A 跑过的 7 ms 没有额外的地方帮它攒着。假如当时 CPU 正在处理 B 的系统调用，走的是内核态 Trap 路径，我写在 `usertrap()` 里的计数也不会增加。

**这个实验用离散的时钟中断近似统计用户态运行时间。** 想明白这一点，我就知道可以直接利用 xv6 已经配置好的定时器，调度器也无须改动。


#### 2. `fn` 到底是干什么的?

在 `usertrapret` 有下面这几段代码：

```c
uint64 fn = TRAMPOLINE + (userret - trampoline);
((void (*)(uint64, uint64))fn)(TRAPFRAME, satp);
```

我第一次读到这里的时候，注意力几乎全在 `w_sepc(p->trapframe->epc)` 上。它能解释为什么改写 `epc` 就能让闹钟响起来。可把这两行单独拎出来以后，我又有好几个问题。

> “那计算出来的这个函数指针是用户态函数的指针还是内核态函数的指针？”
>
> “那把它算出来有什么用？”
>
> “那 fn 具体是在哪里被使用的？”

现在回头看，最后一个问题应该先答。

##### `fn` 算出来以后，究竟用在了哪里？

我还在往后找哪里用到了 `fn`，其实它在下一行就用上了。`fn` 的声明类型是 `uint64`，它先存下 `userret` 的入口地址。下一行把这个整数转换成函数指针，紧跟着的 `(TRAPFRAME, satp)` 就是调用。把这一步拆开写，意思就清楚了。

```c
typedef void (*UserRetFn)(uint64, uint64);
UserRetFn enter_userret = (UserRetFn)fn;
enter_userret(TRAPFRAME, satp);
```

调用时 CPU 还在 S-mode，使用内核页表。`a0` 带着 `TRAPFRAME`，`a1` 带着即将写入 `satp` 的用户页表配置。CPU 从 `fn` 指向的地址开始执行 `userret`，此后就沿着汇编指令往下走。

这也解释了为什么不能照着这句去调用 `periodic`。`userret` 是内核准备好的一段汇编代码，当前页表允许 CPU 在 S-mode 执行它。`periodic` 要在用户态运行，普通的函数指针调用不会替我切换页表、恢复用户栈或改变特权级。

用一个具体的场景对照就更清楚了。假如 `p->funcaddr` 恰好等于 0，`fn` 仍然会是一个很高的地址。两者没有谁算错，因为接下来有两次目的地不同的跳转。第一次要让内核进入 `userret`，第二次才轮到用户的 `periodic`。

##### 既然知道 `userret` 的地址，为什么还要算一遍？

我最初把 `TRAMPOLINE` 理解成了物理页的起始地址。把大小写两个符号放在一起才看清它们各自的作用。

- 小写 `trampoline` 是 `kernel/trampoline.S` 里标记这段汇编代码起点的标签。`userret - trampoline` 算出 `userret` 距离这个起点多少字节。
- 大写 `TRAMPOLINE` 是 `kernel/memlayout.h` 中的宏，值为 `MAXVA - PGSIZE`。它指定这段代码在两套页表里共同使用的**高位虚拟页起始地址**。

举个例子，假设 `trampoline` 的链接地址是 `0x80006000`，`userret` 在页内的偏移量是 `0x100`。在内核页表下，下面两个地址都能找到同一条入口指令。

| 入口地址的算法 | 得到的虚拟地址 | 内核页表 | 用户页表 |
|---|---|---|---|
| `0x80006000 + 0x100` | `0x80006100` | 有映射 | 无此映射 |
| `0x3ffffff000 + 0x100` | `0x3ffffff100` | 有映射 | 有映射 |

如果从第一行的地址进入 `userret`，写入 `satp` 之后，CPU 还要从这个地址附近取下一条指令，用户页表却没有对应的映射。通过 `fn` 调用时，CPU 在切换页表**之前**就已经跳到了第二行的地址。两套页表都把这段高位虚拟地址映射到同一个物理页，后续指令自然还能接着执行。

>总之，这里其实就是通过先算出 userret 与 trampoline 的 offset，再把这个 offset 加到高位 TRAMPOLINE 上，这样就保证无论程序用的是用户态页表还是内核态页表都可以找到同一条入口指令（因为高位虚拟地址下，有 TRAMPOLINE 的双重映射，TRAMPOLINE 指定这段代码在两套页表里共同使用的**高位虚拟页起始地址**）。由此就可以为后续程序在内核态中操作用户页表并最终切回用户页表和用户态做铺垫。

### 再倒过来看，谁把 CPU 送到了 `uservec`？

我一度怀疑 `usertrap()` 是个用户态函数，又想过内核中是不是有个循环，每个时钟周期都要执行一次 `if (which_dev == 2)`。这里有两个概念要分开。一个定时器 tick 通常跨过很多个 CPU 时钟周期。等我写的 `if` 得到执行时，Trap 早已发生，`devintr()` 也已经判断出了它的来源。

那我为什么在 C 代码里找不到调用 `uservec` 的那一行？答案藏在上一次返回用户空间之前。`usertrapret()` 提前做了这件事。

```c
w_stvec(TRAMPOLINE + (uservec - trampoline));
```

这行代码先把 `uservec` 的入口地址写进 `stvec`，当下并不跳转。以我做的 2021 版 xv6 为例，时钟中断先由机器态的 `timervec` 处理，它再请求一次 S 态软件中断。假设 CPU 响应这次软件中断时正在执行用户代码，接下来就会发生三件事。

1. 硬件把用户程序的返回位置记入 `sepc`，进入 S-mode，按 `stvec` 跳到 `uservec`。此时 `satp` 还没变，CPU 仍在使用用户页表。

2. `uservec` 通过交换 `a0` 和 `sscratch` 拿到 `TRAPFRAME` 地址，保存用户寄存器，取出预先备好的内核栈顶、CPU 编号、内核页表配置和 `usertrap` 入口。切换到内核页表后，它才跳到 `usertrap()`。

3. `usertrap()` 把 `stvec` 改回 `kernelvec`，将 `sepc` 保存到 `p->trapframe->epc`，再分辨这次 Trap 的原因。只有确认是时钟中断，才会进入我写的闹钟计数分支。

所以 `uservec` 和 `usertrap()` 名字里的 `user` 说的是 Trap 来自用户态。**从 `uservec` 的第一条指令开始，CPU 就已经在内核态了。** 如果时钟中断打断的是正常执行中的内核代码，走的则是 `kernelvec` 和 `kerneltrap()`。反过来，用户发起系统调用也会经过 `uservec`，但不会给闹钟加一个 tick。

这两条路径也让我明白为什么时钟中断可以引发调度，闹钟却未必增加一次计数。

```mermaid
sequenceDiagram
    participant U as 原程序
    participant K as xv6 内核
    participant H as 同进程的 periodic
    U->>K: sigalarm 注册间隔和入口
    K->>U: 注册完成后继续原程序
    U->>K: 第一个用户态 tick
    K->>U: 计到 1 后恢复原程序
    U->>K: 第二个 tick 在 P 处打断
    K->>K: 备份现场，置位，计数归零，epc 改为 H
    K->>H: userret 执行 sret，进入 H
    opt 处理函数还没结束又来了时钟中断
        H->>K: 进入 usertrap
        K->>H: 跳过本轮计数，调度后继续处理函数
    end
    H->>K: sigreturn 通过 ecall 再次进入内核
    K->>K: 恢复现场，解除标志，保留原 a0
    K->>U: userret 执行 sret，回到 P
```

### 总结与心得
这个 lab 代码量不大但是做起来确实不算简单，让我非常深刻的感受和了解了用户态与内核态之间切换的过程，确实还是收益颇多。