# sysinfo_lab 题解
## 目录
- [题目要求](#题目要求)
- [该 Lab 修改过的文件](#该-lab-修改过的文件按修改程度从简单到复杂排列)
- [核心函数总结](#核心函数总结)
- [Sysinfo 系统调用执行流程](#sysinfo-系统调用执行流程)
- [kalloc.c 重要函数拆解及函数实现](#kallocc-重要函数拆解及函数实现)
- [proc.c 重要函数拆解及函数实现](#procc-重要函数拆解及函数实现)
- [sysproc.c 重要函数拆解及函数实现](#sysprocc-重要函数拆解及函数实现)
- [心得体会](#心得体会)
---


## 题目要求
### **Sysinfo（中等难度）**

>在这个作业中，你将添加一个系统调用 sysinfo，用于收集正在运行系统的信息。该系统调用接收一个参数：一个指向 struct sysinfo 的指针（参见 kernel/sysinfo.h）。内核应填写该结构体的各个字段：freemem 字段应设置为空闲内存的字节数，nproc 字段应设置为状态不是 UNUSED 的进程数量。我们提供了一个测试程序 sysinfotest；如果它打印出 "sysinfotest: OK"，你就通过了这个作业。

一些提示：

- 在 Makefile 的 UPROGS 中添加 $U/_sysinfotest

- 运行 make qemu；user/sysinfotest.c 会编译失败。按照上一个作业中的相同步骤添加系统调用 sysinfo。为了在 user/user.h 中声明 sysinfo() 的原型，你需要预先声明 struct sysinfo 的存在：

```c
struct sysinfo;
int sysinfo(struct sysinfo *);
```

- 修复编译问题后，运行 sysinfotest；它会失败，因为你还没有在内核中实现该系统调用。

- sysinfo 需要把一个 struct sysinfo 复制回用户空间；可以参考 sys_fstat()（kernel/sysfile.c）和 filestat()（kernel/file.c）中如何使用 copyout() 的示例。

- 为了收集空闲内存量，在 kernel/kalloc.c 中添加一个函数。

- 为了收集进程数量，在 kernel/proc.c 中添加一个函数。
![alt text](image.png)
![alt text](image-1.png)


## 该 Lab 修改过的文件（按修改程度从简单到复杂排列）
- 

| 顺序 | 文件 | 修改内容 | 新增函数 / 声明 / 定义 |
|---|---|---|---|
| 1 | `Makefile` | 将 Sysinfo 测试程序添加到用户程序编译列表中。 | 添加 `$U/_sysinfotest` |
| 2 | `user/user.h` | 声明用户态的 Sysinfo 系统调用接口，并前向声明结构体。 | `struct sysinfo;`<br>`int sysinfo(struct sysinfo *);` |
| 3 | `user/usys.pl` | 为 Sysinfo 系统调用生成用户态汇编入口。 | `entry("sysinfo");` |
| 4 | `kernel/syscall.h` | 为 Sysinfo 系统调用分配系统调用编号。 | `#define SYS_sysinfo 23` |
| 5 | `kernel/sysinfo.h` | 新建头文件，定义存储系统信息的结构体。 | `struct sysinfo {`<br>`    uint64 freemem;`<br>`    uint64 nproc;`<br>`};` |
| 6 | `kernel/defs.h` | 声明新增的内核函数，使其他内核文件能够调用。 | `uint64 freemem(void);`<br>`uint64 proc_count(void);` |
| 7 | `kernel/syscall.c` | 将 Sysinfo 系统调用注册到内核系统调用分发表中。 | 函数声明：<br>`extern uint64 sys_sysinfo(void);`<br><br>系统调用表增加：<br>`[SYS_sysinfo] sys_sysinfo,` |
| 8 | `kernel/kalloc.c` | 增加空闲物理内存统计功能，通过遍历空闲物理页链表计算空闲内存总量。 | `uint64 freemem(void);`<br>功能：遍历 `kmem.freelist`，统计空闲物理页数量，最后乘以 `PGSIZE`，得到空闲内存的字节数。 |
| 9 | `kernel/proc.c` | 增加进程数量统计功能，遍历进程表并统计有效进程数量。 | `uint64 proc_count(void);`<br>功能：遍历 `proc` 进程数组，统计状态不为 `UNUSED` 的进程数量。读取每个进程状态时使用对应的 `p->lock` 保护。 |
| 10 | `kernel/sysproc.c` | 实现 Sysinfo 系统调用的内核处理函数，整合内存和进程统计结果，并将结构体复制到用户空间。 | `uint64 sys_sysinfo(void);`<br>功能：<br>1. 使用 `argaddr()` 获取用户传入的结构体地址。<br>2. 调用 `freemem()` 获取空闲内存大小。<br>3. 调用 `proc_count()` 获取进程数量。<br>4. 填充 `struct sysinfo`。<br>5. 使用 `copyout()` 将结构体复制到用户空间。 |

## 核心函数总结

| 函数 | 所在文件 | 功能 |
|---|---|---|
| `freemem()` | `kernel/kalloc.c` | 统计系统空闲物理内存的字节数。 |
| `proc_count()` | `kernel/proc.c` | 统计状态不为 `UNUSED` 的进程数量。 |
| `sys_sysinfo()` | `kernel/sysproc.c` | 获取内存和进程信息，并通过 `copyout()` 返回用户空间。 |

## Sysinfo 系统调用执行流程

用户程序调用：

`sysinfo(struct sysinfo *info)`

内核执行流程：

1. 用户态通过系统调用入口进入内核。
2. `syscall()` 根据系统调用编号找到 `sys_sysinfo()`。
3. `sys_sysinfo()` 使用 `argaddr()` 获取用户空间地址。
4. 调用 `freemem()` 和 `proc_count()` 获取系统信息。
5. 填充 `struct sysinfo`。
6. 使用 `copyout()` 将结果复制到用户空间。
7. 返回 `0` 表示成功，返回 `-1` 表示失败。
![alt text](image-2.png)



## kalloc.c 重要函数拆解及函数实现
### 代码示例
```c
extern char end[]; // first address after kernel. 内核映像结束地址
                   // defined by kernel.ld.

struct run {
  struct run *next;  //链表节点结构体，里面前8位储存下一个节点的结构体指针。在该链表被使用并转换成页时，这8位会被覆盖，不占用页的空间
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;   //kmem 结构体负责管理空闲链表

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}   //初始化 kmem 结构体，调用 freerange 初始化一个链表 

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start); // PGROUNDUP 是一个宏，可以找到当前地址最近的符合地址对齐要求的地址 
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
} //定义指针 p ，使 p 指向离初始地址最近的符合地址对齐要求的地址，并把从 p 开始一直到 pa_end 这段地址中的所有链节都 kfree 初始化

void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)   //PHYSTOP 可用物理内存区域的结束地址
    panic("kfree");                                                            //PGSIZE 每一页 4096 bytes
                                                                               // pa % PGSIZE != 0 地址没有按照页面大小对齐
                                                                               // (char*)pa < end 地址位于内核映像占用区域之前
                                                                               // pa >= PHYSTOP 地址超出了可用物理内存范围

 
  memset(pa, 1, PGSIZE);   //memset 将指定内存区域中的每一个字节（00000001）设置为指定的值。

  r = (struct run*)pa;

  acquire(&kmem.lock);  //acquire 获取指定的自旋锁，确保当前 CPU 能够安全地操作受锁保护的共享数据。
  r->next = kmem.freelist;
  kmem.freelist = r;  // 头插法插入一个新节点
  release(&kmem.lock);  //release 释放锁，以便其他 CPU 获取锁
}



void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // memset 将指定内存区域中的每一个字节（00000001）设置为指定的值。（这里的5是随便取的，无实际意义）
  return (void*)r;
}// 取出一个空闲节点并把它转换成页


// freenum 的具体要求：
// 1. 获取当前空闲物理内存的总量。
// 2. 以字节（Bytes）为单位返回统计结果。
// 3. 统计结果将供后续 sysinfo 系统调用使用，对应 struct sysinfo 中的 freemem 字段。

uint64 
freemem(void)
{
  uint64 sum=0;
  
  acquire(&kmem.lock);
  
  struct run* next_run=kmem.freelist;
  while(next_run!=0)
  {
    next_run=next_run->next;
    sum++;
  }
  release(&kmem.lock);
  return (uint64)(sum*PGSIZE);
}  //遍历这个链表并统计空闲链表数量，记得 acquire 和 release 锁，保护正在操作的链表
```

### 自旋锁的作用
>自旋锁（Spinlock）的核心作用：更准确地说：通过 kmem.lock，多个 CPU 可以安全地访问同一个空闲链表，但同一时刻只能有一个 CPU 操作受这把锁保护的链表。

- 例如：
| CPU  | 操作      | 结果                               |
| ---- | --------- | ---------------------------------- |
| CPU 0 | freemem() | 获取锁，统计空闲页                 |
| CPU 1 | kalloc()  | 等待 CPU 0 释放锁                  |
| CPU 2 | kfree()   | 等待 CPU 0 释放锁                  |
| CPU 0 | 释放锁    | CPU 1 或 CPU 2 可以竞争获取锁      |

**这样就避免了多个 CPU 同时修改链表，导致链表指针混乱、同一个物理页被重复分配等问题。**

**这里有一个重要概念：**
- 并发（Concurrency）：多个 CPU 可以同时执行不同的任务。
- 互斥（Mutual Exclusion）：对于受同一把锁保护的临界区，同一时刻只允许一个 CPU 进入。
所以，自旋锁并没有禁止多个 CPU 使用空闲链表，而是让它们按照安全的方式轮流访问。


## proc.c 重要函数拆解及函数实现
```c
struct proc proc[NPROC];  // 定义一个名叫 proc 的数组，数组里面存放着 NPROC 个 struct proc 类型的进程结构体。

void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };  //创建一个指针数组，把 states[i] 的状态与它们的状态名（实际上是字符串）建立映射
  struct proc *p;
  char *state;

  printf("\n");
  for(p = proc; p < &proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])  //NELEM 计算数组的元素个数
      state = states[p->state];
    else
      state = "???";
    printf("%d %s %s", p->pid, state, p->name);
    printf("\n");
  }  //筛选并打印出状态正常且不是 UNUSED 状态的进程
}


uint64
proc_count(void)  //实际上我这个 proc 函数的实现就是参考上面那个 procdump 函数来写的
{

  struct proc *p;
  uint64 cnt_state=0;

  for(p=proc;p<&proc[NPROC];p++)  
  {
    acquire(&p->lock);
    if(p->state==UNUSED)
    {
      release(&p->lock);
      continue;
    }
    else
    {
      cnt_state+=1;
      release(&p->lock);
    }
      
  }
  
  return  cnt_state; //遍历整个 proc 数组并且找出其中状态不是 UNUSED 的进程，记得 acquire 和 release 锁
}
```


## sysproc.c 重要函数拆解及函数实现
```c
#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "sysinfo.h"  //一定要记得加这个头文件！！！当时检查了好久报错才检查出来

uint64
sys_sysinfo(void)
{
  uint64 addr;
  uint64 new_freemem;
  uint64 proc_num;
  struct sysinfo new_sysinfo;
  
  if(argaddr(0,&addr)<0) //取用户态传进来（实际上存到了 a0 寄存器中）的进程地址
  {
    return -1;  
  }

  new_freemem=freemem();  //调用 freenum 取当前空闲字节数（内存大小）
  proc_num=proc_count();  //调用 proc_count 取当前状态不为 UNUSED 的进程数
  new_sysinfo.freemem=new_freemem;
  new_sysinfo.nproc=proc_num;

  struct proc *p=myproc();

  if(copyout(p->pagetable,addr,(char*)&new_sysinfo,sizeof(new_sysinfo))<0)  //将数据传回拷贝到用户态传入的地址中方便用户态了解当前参数
  {
    return -1; // 不成功就返回 -1 
  }
  
  return 0;

}
```

## 心得体会
这个 lab 给我最大的收获就是清楚的了解了用户态和内核态是如何交互的。我知道了`从用户态中调用一个函数->内核态根据需求调用相应的内核态函数->将结果写入相应地址再返回用户态`的全过程。这个 lab 对代码编程的要求不算特别高，只需要理解到要求，适当参考对应的函数都能自己实现。但是最重要的是理解那种`牵一发而动全身`的感觉，就是你每次想要实现一个新的系统调用，就要修改用户态函数相关文件，用户态声明相关文件，内核态函数相关文件，内核态声明相关文件，宏定义，usys.pl 文件.....这是完善操作系统必经的一环，可以很好地增强我们大型项目规范编程的意识，理解到不同功能函数分类存到不同文件中的重要性。