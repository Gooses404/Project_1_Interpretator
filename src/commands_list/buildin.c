#include <stdio.h>
#include "commands.h"
#include "executor.h"


int myth_pwd(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    char dir[PATH_MAX];
    if (getcwd(dir, sizeof(dir)) != NULL) {
        fprintf(stdout,"%s\n", dir);
        fflush(stdout); // поскольку буферизованный вывод
    } else {
        fprintf(stderr, "mysh: pwd: %s\n", strerror(errno));
        return 1;

    }
    return 0;
}
int myth_exit(char **argv){
    if(config.interactive)
        write(STDOUT_FILENO,"logout\n",7);
    if (!argv || !argv[1]) {
        return config.last_status;
    }
    char *check = NULL;
    strtol(argv[1],&check,10);// приводим строку к десятичному числу

    if((check && *check != '\0') 
     || argv[1][0] == '\0'){ //защита от пустого аргумента 
        fprintf(stderr,"mysh: exit: %s: numeric argument required\n",argv[1]);
        return -2;  
    }
    
    if(argv[2]){
        fprintf(stderr,"mysh: exit: too many arguments\n");
        return -2;
    }
    return atoi(argv[1]) & 0xFF; //обрезаем от 0 до 255 
}

int myth_cd(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if (!argv[1]) {
        const char *home = getenv("HOME");
        if(!home){
            fprintf(stderr,"mysh: cd: HOME not set\n");
            return 1;
        }
        if(chdir(home) != 0){
            fprintf(stderr,"mysh: cd: HOME %s\n", strerror(errno));
            return 1;
        }
        return 0;
        
    }
    if(argv[2]){
        fprintf(stderr,"mysh: cd: %s: too many arguments\n",argv[2]);
        return 1;
    }
    if(chdir(argv[1]) != 0){
        fprintf(stderr, "mysh: cd: %s: %s\n", argv[1], strerror(errno));
        return 1;
    }
    return 0;
}

#define FLAG_N 0b01

int myth_echo(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    unsigned char flags = 0;
    // 00000000
    // 0:-n
    int i = 1;
    while(argv[i] != NULL && strcmp(argv[i], "-n") == 0) { //оригинальный echo сьедает все -n подряд
            flags |= FLAG_N;
            ++i;
        }
    while(argv[i] != NULL){

        write(STDOUT_FILENO,argv[i],strlen(argv[i]));
        if(argv[i + 1] != NULL){
            write(STDOUT_FILENO," ",1);
        }    
        ++i;
    }
    if(!(flags & FLAG_N)){
        write(STDOUT_FILENO,"\n",1);
    }

    return 0;
}

int myth_help(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }

    struct dict{
        const char *name;
        const char *desc;
    };
        struct dict help_topics[] = { // сразу создаем массив ключей и значений (словарь)
        {"cd",   "cd [dir]    - смена каталога ~ рабочей директории\n"},
        {"pwd",  "pwd         - вывод текущего каталога\n"},
        {"echo", "echo [-n][аргументы] - вывод аргументов\n"},
        {"help", "help [name] - справка по встроенным командам\n"},
        {"exit", "exit [code] - завершение работы интерпретатора\n"},
        {"jobs", "jobs        - список заданий\n"},
        {"fg",   "fg [%n]     - перевод задания на передний план\n"},
        {"bg",   "bg [%n]     - продолжение остановленного задания в фоне\n"},
        {"wait", "wait [pid|%n] - ожидание завершения заданий\n"},
        {"kill", "kill [-s SIG | -SIG] pid - отправка сигнала процессу или заданию\n"},
    };
    int topic_count = (int)(sizeof(help_topics) / sizeof(help_topics[0]));

    if (!argv[1]) {
        for (int i = 0; i < topic_count; ++i) {
            write(STDOUT_FILENO, help_topics[i].desc, strlen(help_topics[i].desc));
        }
        return 0;
    }

    if (!is_buildin(argv[1])) {
        fprintf(stderr, "mysh: help: no help topics match '%s'\n", argv[1]);
        return 1;
    }

    for (int i = 0; i < topic_count; ++i) {
        if (strcmp(argv[1], help_topics[i].name) == 0) {
            write(STDOUT_FILENO, help_topics[i].desc, strlen(help_topics[i].desc));
            return 0;
        }
    }
    return 1;
}
