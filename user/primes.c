// 第二部分：Primes Lab（素数筛选实验）
// MIT 6.828 Operating System Engineering · xv6 Lab
// 1. 实验名称与难度
// Primes（素数筛选）
// - 难度一：Moderate（中等）
// - 难度二：Hard（困难）
// 2. 实验目标（实验描述）
// 使用管道（Pipes）实现一个并发版本的素数筛选程序（Prime Sieve）。

// 这个思想由 Doug McIlroy 提出，他也是 Unix 管道机制的发明者。

// 这篇文章 中间部分的图片以及图片周围的文字，解释了如何实现这种算法。

// 你的解决方案应该写在：
// user/primes.c


// 你的目标是使用 pipe 和 fork 建立一条流水线（Pipeline）。

// 具体要求如下：
// 1. 第一个进程将数字 2 到 35 输入流水线。
// 2. 对于每一个素数，都需要安排创建一个进程。
// 3. 每个进程通过一条管道从左侧邻居读取数据。
// 4. 每个进程再通过另一条管道向右侧邻居写入数据。
// 由于 xv6 的文件描述符（File Descriptors）和进程（Processes）数量有限，因此第一个进程只需要生成到 35 的数字即可。
// 3. 实验提示（Some hints）
// 提示 1：及时关闭不需要的文件描述符
// 注意关闭进程不需要使用的文件描述符，否则在第一个进程还没有处理完数字 35 之前，程序就可能耗尽 xv6 的系统资源。
// 提示 2：等待整个流水线结束
// 当第一个进程处理完数字 35 后，它应该等待整个流水线终止。

// 这里的整个流水线包括：
// - 子进程（Children）。
// - 孙进程（Grandchildren）。
// - 更深层次创建的其他后代进程。
// 因此，主进程 primes 只有在以下两个条件都满足后才能退出：
// 1. 所有输出内容都已经打印完成。
// 2. 其他所有 primes 进程都已经退出。
// 提示 3：理解 read 的返回值
// 当管道的写入端关闭时，read 会返回 0。

// 这意味着读取端可以通过检查 read 的返回值，判断管道是否已经结束输入。
// 提示 4：直接传输整数
// 最简单的方式是直接向管道写入 32 位（4 字节）的整数，而不是使用格式化 ASCII 文本进行 I/O 操作。

// 也就是说，可以直接传递 int，而不需要先把整数转换成字符串。
// 提示 5：按需创建进程
// 只有在真正需要的时候，才创建流水线中的进程。

// 不要提前创建所有进程。
// 提示 6：修改 Makefile
// 需要将这个程序添加到 Makefile 中的 UPROGS 列表，以便 xv6 在编译时包含它。


// #include "kernel/types.h"
// #include "kernel/stat.h"
// #include "user/user.h"

// void sieve(int left_pipe[])
// {
//     int p;
//     if(read(left_pipe[0],&p,sizeof(int))==0)
//     {
//         close(left_pipe[0]);
//         return ;
//     }

//     printf("prime %d\n",p);
    
//     int right_pipe[2];
    
//     pipe(right_pipe);
//     if(fork()==0)
//     {
//         close(right_pipe[1]);
//         close(left_pipe[0]);
//         sieve(right_pipe);
//     }

//     else
//     {
//         int n;
//         close(right_pipe[0]);
//         while(read(left_pipe[0],&n,sizeof(int))==sizeof(int))
//         {
//             if(n%p!=0)
//             {
//                 write(right_pipe[1],&n,sizeof(int));
                
//             }
//         }
//         close(left_pipe[0]);
//         close(right_pipe[1]);
//         wait(0);
//     }
// }


// int main()
// {
//     int initial_pipe[2];
//     pipe(initial_pipe);

//     if(fork()==0)
//     {
//         close(initial_pipe[1]);
//         sieve(initial_pipe);
//         exit(0);
//     }

//     else
//     {
//         close(initial_pipe[0]);
//         for(int i=2;i<=35;i++)
//         {
//             write(initial_pipe[1],&i,sizeof(int));

//         }
//         close(initial_pipe[1]);
//         wait(0);
//     }

//     exit(0);

// }

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int sieve(int left_pipe[])
{
    int p;
    int ret = read(left_pipe[0], &p, sizeof(int));

    if(ret == 0)
    {
        close(left_pipe[0]);
        return 0;
    }

    if(ret != sizeof(int))
    {
        printf("read failed\n");
        close(left_pipe[0]);
        return -1;
    }

    printf("prime %d\n",p);

    int right_pipe[2];
    
    if(pipe(right_pipe)<0)
    {
        printf("pipe failed");
        close(left_pipe[0]);
        return -1;
    }

    int pid=fork();
    if(pid<0)
    {
        printf("fork failed");
        close(right_pipe[0]);
        close(right_pipe[1]);
        close(left_pipe[0]);
        return -1;
    }
    
    
    else if(pid==0)
    {
        
        close(right_pipe[1]);
        close(left_pipe[0]);
        int result=sieve(right_pipe);
        exit(result==0?0:1);
        
    }

    else
    {
        close(right_pipe[0]);
        int n;
        int error=0;

        while(1)
        {
            ret=read(left_pipe[0],&n,sizeof(int));
            if(ret==0)
            break;

            if(ret!=sizeof(int))
            {
                printf("read failed\n");
                error = 1;
                break;
            }
            
            if(n%p!=0)
            {
                if(write(right_pipe[1],&n,sizeof(int))!=sizeof(int))
                {
                    printf("write failed\n");
                    error = 1;
                    break;
                }
                
            }
        
        }
        close(right_pipe[1]);
        close(left_pipe[0]);
    
    
    int status;

    if(wait(&status) < 0)
    {
        printf("wait failed\n");
        error = 1;
    }
    else if(status != 0)
    {
        printf("child process failed\n");
        error = 1;
    }

    return error!=0 ? -1 : 0;
    }
}

int main()
{
    int initial_pipe[2];
    
    if(pipe(initial_pipe)<0)
    {
        printf("pipe failed");
        exit(1) ;
    }
    
    int pid=fork();
    if(pid<0)
    {
        printf("fork failed");
        close(initial_pipe[0]);
        close(initial_pipe[1]);
        exit(1) ;
    }
    
    else if(pid==0)
    {
        close(initial_pipe[1]);
        int result=sieve(initial_pipe);
        exit(result==0 ? 0:1);
    }
    
    else
    {
        close(initial_pipe[0]);
        int error=0;
        
        for(int i=2;i<=35;i++)
        {
            if(write(initial_pipe[1], &i, sizeof(int)) != sizeof(int))
            {
                printf("write failed\n");
                error = 1;
                break;
            }
        }
        close(initial_pipe[1]);
        
        int status;

        if(wait(&status) < 0)
        {
            printf("wait failed\n");
            error = 1;
        }
        else if(status != 0)
        {
            printf("sieve process failed\n");
            error = 1;
        }

        exit(error!=0 ? 1 : 0);
    }
    exit (0);

}
