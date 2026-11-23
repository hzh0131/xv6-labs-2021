// pingpong 实验题目翻译

// > 
// > 来源：MIT 6.828 xv6 实验指导

// 编写一个程序，利用 UNIX 系统调用，通过**两条管道（每个方向一条管道）**，在两个进程之间来回传递一个字节（乒乓收发）。

// 流程要求：
// 父进程向子进程发送一个字节；
// 子进程打印 `<pid>: received ping`，其中 `<pid>` 是子进程的进程 ID；接着把这个字节写回管道发给父进程，然后退出；
// 父进程读取子进程发回来的字节，打印 `<pid>: received pong`，然后退出。

// 你的代码需要写在文件 `user/pingpong.c` 中。

// ### 一些提示

// - 使用 `pipe` 系统调用创建管道。
// - 使用 `fork` 创建子进程。
// - 使用 `read` 从管道读数据，`write` 向管道写数据。
// - 使用 `getpid` 获取当前调用进程的进程 ID。
// - 在 Makefile 里把这个程序添加到 `UPROGS` 列表中。

// xv6 的用户程序可用的库函数数量有限，可以在 `user/user.h` 里查看全部可用函数；库源码（系统调用之外的部分）位于 `user/ulib.c`、`user/printf.c`、`user/umalloc.c`。

// 在 xv6 的 shell 中运行该程序，应当输出如下内容：

// ```
// $ make qemu
// ...
// init: starting sh
// $ pingpong
// 4: received ping
// 3: received pong
// $
// ```

// 只要你的程序能够在两个进程之间完成一字节的交互，并且输出格式和上面示例一致，你的实现就是正确的。
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main()
{
    int p2c[2];
    int c2p[2];
    
    char buf[1];
    int pid;

    if(pipe(c2p)<0||pipe(p2c)<0)
    {
        fprintf(2,"pipe failed\n");
        exit(1);
    }
    
    pid=fork();
    
    if(pid<0)
    {
        fprintf(2,"fork failed\n");
        exit(1);
    }
    
    if(pid==0)
    {
        //child
        close(p2c[1]);
        close(c2p[0]);

        if(read(p2c[0],buf,1)!=1)
        {
            fprintf(2, "child: read failed\n");
            exit(1);
        }
        printf("%d: received ping\n",getpid());

        if(write(c2p[1],buf,1)!=1)  //write(fd, buf, n) 的三个参数分别是：写到哪个 fd、数据从哪块内存来、写多少字节；返回值是实际写出的字节数。
        {
            fprintf(2,"child:write failed");
            exit(1);
        }

        close(p2c[0]);
        close(c2p[1]);
        exit(0);
    }

    // parent
    close(p2c[0]);
    close(c2p[1]);

    buf[0]='x';
    if(write(p2c[1],buf,1)!=1)
    {
        fprintf(2, "parent: write failed\n");
        exit(1);
    }

    if(read(c2p[0],buf,1)!=1)
    {
        fprintf(2,"parent:read failed");
        exit(1);
    }
    
    printf("%d: received pong\n", getpid());
    close(p2c[1]);
    close(c2p[0]);
    wait(0);
    exit(0);

}