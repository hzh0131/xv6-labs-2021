// ## find（难度：中等）

// 编写一个简易版 UNIX 的 find 程序：在目录树里找出所有名字匹配指定名称的文件。你的代码需要写在 `user/find.c` 文件中。

// ### 提示

// - 参考 `user/ls.c`，学习读取目录的写法
// - 使用递归，让 find 能够进入子目录查找
// - **不要递归进 `.`（当前目录）和 `..`（上一级目录）**
// - QEMU 多次运行之间，文件系统改动会保留；想要干净的文件系统，执行 `make clean`，再执行 `make qemu`
// - 你需要使用 C 语言字符串，可以参考《C 程序设计语言（K&R）》5.5 节
// - 注意：`==` 不能像 Python 那样比较字符串，要用 `strcmp()`
// - 在 Makefile 的 `UPROGS` 里加入这个程序

// ### 正确性标准

// 当文件系统里存在文件 `b` 和 `a/b` 时，你的程序输出应该和下面示例一致：

// ```
// $ make qemu
// ...
// init: starting sh
// $ echo > b
// $ mkdir a
// $ echo > a/b
// $ find . b
// ./b
// ./a/b
// ```
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"


// 简单拼接函数，dst 是目标缓冲区，src1/src2 是两段路径
void concat_path(char *dst, int dstsize, const char *src1, const char *src2)
{
    int i = 0, j = 0;
    // 复制第一段
    while(src1[i] != '\0' && i < dstsize - 1) {
        dst[i] = src1[i];
        i++;
    }
        // 加 /
        if(i < dstsize - 1) {
            dst[i++] = '/';
        }
            
        // 复制文件名
        while(src2[j] != '\0' && i < dstsize - 1) {
            dst[i++] = src2[j];
            j++;
        }
            dst[i] = '\0'; // 字符串结束符
    }

            



void find(char *current_path,char *target_name)
{
    int fd=open(current_path,0);  //0 表示read_only
    if(fd<0)
    {
        fprintf(2, "find: cannot open %s\n", current_path);
        return ;
    }
    struct dirent de;  //dirent 结构体中两个元素：inum 与 name
    char newpath[256];
    
    
    while((read(fd,&de,sizeof(de)))==sizeof(de))  //read 的三个参数含义是：1.文件描述符 2.要写入的 dirent 类型结构体的结构体指针 3.读取的字节数
                                                  //read 的返回值是成功读取的字节数                      
    {
        if(de.inum==0)
        {
            continue;
        }

        else if(strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
        {
            continue;
        }

        
        // 这里本来可以直接用 snprintf(newpath,sizeof(newpath),"%s/%s",current_path,de.name); 把 current_path和de.name拼接起来，
        // 但是 xv6 中没有这个函数，所以只能手动实现

        concat_path(newpath,sizeof(newpath),current_path,de.name);

        struct stat st;
        if(stat(newpath,&st)<0) // 空文件
        {
            continue;
        }

        if(strcmp(de.name, target_name) == 0)
        {
            printf("%s\n",newpath);
        }

        if(st.type==T_DIR)
        {
            find(newpath,target_name);

        }
        
    }
    close(fd);
    return ;

}

int main(int argc,char* argv[])  
{
    if(argc!=3)
    {
        printf("invalid input\n");
        exit(1);
    }

    find(argv[1],argv[2]);
    exit(0);

}