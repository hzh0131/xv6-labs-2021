#include "kernel/types.h"
#include "user/user.h"
#include "kernel/param.h"

int main(int argc,char *argv[])
{
    
    if(argc < 2)
    {
        printf("usage: xargs command [args...]\n");
        exit(1);
    }

    if(argc>=MAXARG)
    {
        printf("too many arguments\n");
        exit(1);
    }
    
    char input[512];
    char k=0;
    char *old_argv[MAXARG]; 
    int i=1; // xargs 的对应下标
    int j=argc-1;
    int eof=0;
    
    for(;i<argc;i++)
    {
        
        // if(!strcpy(new_argv[j],input[i]))
        // {
        //     printf("strcpy failed");
        //     exit(1);
        // }
        old_argv[i-1]=argv[i];
    }
    
    while(1)
    {
        int cnt = 0;

        while(1)
        {
            int n = read(0, &k, 1);

            if(n == 0)
            {
                // EOF
                eof=1;
                break;
            }

            if(n < 0)
            {
                printf("read failed\n");
                exit(1);
            }

            if(k == '\n')
                break;

            if(cnt >= sizeof(input)-1)
            {
                printf("input too long\n");
                exit(1);
            }

            input[cnt++] = k;
        }

    if(eof&&cnt==0)
    {
        break;
    }
    
    input[cnt] = '\0';

    // 在这里执行命令
    
    
    // for(;i<argc;i++)  //找出 xargs
    // {
    //     if(strcmp(argv[i],"xargs")==0)
    //     {
    //         break;   
    //     }
    // }

    old_argv[j]=& (input[0]);
    old_argv[j+1]=0;

    int pid=fork();
    if(pid<0)
    {
        printf("fork failed");
        exit(1);
    }
    
    if(pid==0)
    {
        exec(old_argv[0],old_argv);
        printf("exec failed\n");
        exit(1);

        
    }
    
    else if(pid>0)
    {
        wait(0);
    }
    
    if(eof)
    {
        break;
    }

    }

    exit(0);
 
}    
    
   