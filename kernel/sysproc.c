#include "types.h"
#include "riscv.h"
#include "param.h"
#include "defs.h"
#include "date.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_exit(void)
{
  int n;
  if(argint(0, &n) < 0)
    return -1;
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  if(argaddr(0, &p) < 0)
    return -1;
  return wait(p);
}

uint64
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;


  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}


#ifdef LAB_PGTBL
int
sys_pgaccess(void)
{
  // lab pgtbl: your code here.
  int MAXSIZE=32;
  int amount;
  uint64 start_va;
  uint64 return_a;

  if(argaddr(0,&start_va)<0 || argint(1,&amount)<0 || argaddr(2,&return_a)<0)
  {
    return -1;
  }
  
  if(amount > MAXSIZE || amount < 0)
  {
    return -1;
  }
  
  //是否需要加锁，取决于资源是否存在并发访问，以及并发访问是否会破坏正确性，而不是仅仅取决于该资源是否位于内核空间。
  //在本次 Lab 中，由于 xv6 的进程模型和页表隔离机制，你不需要为 sys_pgaccess() 额外引入锁。
  uint32 sign_mask=0;
  uint64 va=start_va;
  
  struct proc* p= myproc();
  pagetable_t pagetable=p->pagetable;
  
  for(int i=0;i<amount;i++)
  {
    pte_t* pte = walk(pagetable,va,0);
    if(pte!=0 && (*pte & PTE_V))
    {
      if(*pte & PTE_A)
      {
        sign_mask =sign_mask | (1U<<i);
        *pte = *pte & (~PTE_A);
      }

      else
      {
        sign_mask =sign_mask & (~PTE_A);
      }

      va=va+PGSIZE;
    }  

    else{
      return -1;
    }
  }
  
  if(copyout(pagetable,return_a,(char*)&(sign_mask),sizeof(sign_mask))<0)
  {
    return -1;
  }
  return 0;
}
#endif

uint64
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}
