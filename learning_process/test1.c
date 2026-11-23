#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>

int main(void)
{
    printf("1. 这行在终端\n");                     /* 此时 1 号 = 终端 */

    int fd = open("out.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    /* 假设 fd = 3 */

    dup2(fd, STDOUT_FILENO);   /* 让 1 号改指向 out.txt（3 号的副本） */
    close(fd);                 /* 3 号已经没用了，关掉 */

    printf("2. 这行进 out.txt\n");                 /* 写 1 号 → 文件 */
    perror("3. 这行也进 out.txt");                 /* perror 也写 1 号 */

    return 0;
}