// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel. 内核映像结束地址
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)   //PHYSTOP 可用物理内存区域的结束地址
    panic("kfree");                                                            //PGSIZE 每一页 4096 bytes
                                                                               // pa % PGSIZE != 0 地址没有按照页面大小对齐
                                                                               // (char*)pa < end 地址位于内核映像占用区域之前
                                                                               // pa >= PHYSTOP 地址超出了可用物理内存范围

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);   //memset 将指定内存区域中的每一个字节（00000001）设置为指定的值。

  r = (struct run*)pa;

  acquire(&kmem.lock);  //acquire 获取指定的自旋锁，确保当前 CPU 能够安全地操作受锁保护的共享数据。
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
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
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}


// 具体要求：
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
}