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
//ошибка при отрицательном коде возврата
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
        return -1;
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
    dict help_topics[] = { // сразу создаем массив ключей и значений (словарь)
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
            write(STDOUT_FILENO, help_topics[i].val, strlen(help_topics[i].val));
        }
        return 0;
    }

    if (!is_buildin(argv[1])) {
        fprintf(stderr, "mysh: help: no help topics match '%s'\n", argv[1]);
        return 1;
    }

    for (int i = 0; i < topic_count; ++i) {
        if (strcmp(argv[1], help_topics[i].name) == 0) {
            write(STDOUT_FILENO, help_topics[i].val, strlen(help_topics[i].val));
            return 0;
        }
    }
    return 1;
}

int myth_jobs(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if(wait_flag)
        child_catcher();
       
    print_jobs();
    return 0;
}
//Может выполняться только при config.interactive == true и config.in_subshell == false
int myth_fg(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    int id = FindJobBySpec(argv[1]);
    pid_t pr_pgid = GetPgitWithId(id);
    tcsetpgrp(config.tty, pr_pgid);
    kill(-pr_pgid, SIGCONT); // продолжаем процесс
    SetJobStatus(id,RUNNING);
    int tmp_status = decode_wait(-pr_pgid);
    if(config.shell_status == -2){
        SetJobStatus(id,STOPPED);        
    config.shell_status = 0;
    }   
    tcsetpgrp(config.tty, getpgrp());//возвращаем терминал

    return tmp_status;
}
//Может выполняться только при config.interactive == true и config.in_subshell == false
int myth_bg(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    int id = FindJobBySpec(argv[1]);
    JobProcessArr* processes= GetProcessesWithId(id);
    //выставляем вручную каждому процессу статус 
    for(int i = 0 ;i < processes->cur_index ; i++){
        processes->head[i].state = RUNNING;
    }
    UpdateJobStatus(id);
    fprintf(stdout,"[%d]+ %s &\n",id,GetCommandWithId(id));
    fflush(stdout);
    kill(-GetPgitWithId(id), SIGCONT); // продолжаем процесс
    SetCurJob(id);
    return 0;
}

int myth_kill(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if (!argv[1]) {
        write(STDERR_FILENO, "mysh: kill: usage: kill [-s SIGNAL | -SIGNAL] pid | jobid ...\n",62);
        return 1;
    }

    int sig = SIGTERM;
    int arg_idx = 1;
    if (argv[arg_idx][0] == '-' && argv[arg_idx][1] != '\0') { // проверка на -s SIGNAL | -SIGNAL
        if (strcmp(argv[1], "--") == 0) {
            arg_idx++;
        } else if (strcmp(argv[1], "-s") == 0) { //сигнал как слово
            if (!argv[2]) {
                write(STDERR_FILENO, "mysh: kill: -s: option requires an argument\n",44);
                return 1;
            }

            sig = parse_signal(argv[2]);
            if (sig < 0) {
                write(STDERR_FILENO, "mysh: kill: ", 12);
                write(STDERR_FILENO, argv[2], strlen(argv[2]));
                write(STDERR_FILENO, ": invalid signal specification\n", 31);
                return 1;
            }
            arg_idx = 3;
        } else {
            sig = parse_signal(argv[1] + 1);
            if (sig < 0) {
                write(STDERR_FILENO, "mysh: kill: ", 12);
                write(STDERR_FILENO, argv[1] + 1, strlen(argv[1] + 1));
                write(STDERR_FILENO, ": invalid signal specification\n", 31);
                return 1;
            }
            arg_idx = 2;
        }
        //Последняя проверка на -- 
        if (argv[arg_idx] && strcmp(argv[arg_idx], "--") == 0) {
            ++arg_idx;
        }
    }

    if (!argv[arg_idx]) {
        write(STDERR_FILENO, "mysh: kill: usage: kill [-s SIGNAL | -SIGNAL] pid | jobid ...\n", 62);
        return 1;
    }

    int ret = 0;
    for (int i = arg_idx; argv[i] != NULL; ++i) {
        if (argv[i][0] == '%') {
            int id = FindJobBySpec(argv[i]);
            pid_t pgid = GetPgitWithId(id);
            if (pgid <= 0) {
                write(STDERR_FILENO, "mysh: kill: ", 12);
                write(STDERR_FILENO, argv[i], strlen(argv[i]));
                write(STDERR_FILENO, ": no such job\n", 14);
                ret = 1;
                continue;
            }
            if (kill(-pgid, sig) != 0) {
                fprintf(stderr, "mysh: kill: (%d) - %s\n", (int)-pgid, strerror(errno));
                fflush(stderr);
                ret = 1;
            }
        } else {
            char *endptr = NULL;
            long val = strtol(argv[i], &endptr, 10);
            if (argv[i][0] == '\0' || (endptr && *endptr != '\0')) {
                write(STDERR_FILENO, "mysh: kill: ", 12);
                write(STDERR_FILENO, argv[i], strlen(argv[i]));
                write(STDERR_FILENO, ": arguments must be process or job IDs\n", 39);
                ret = 1;
                continue;
            }
            if (kill((pid_t)val, sig) != 0) {
                fprintf(stderr, "mysh: kill: (%d) - %s\n", (int)val, strerror(errno));
                fflush(stderr);
                ret = 1;
            }
        }
    }
    return ret;
}

static bool has_running_jobs(void){
    int count = GetJobsCount();
    for (int id = 1; id <= count; ++id) {
        if (GetStateWithId(id) == RUNNING) {
            return true;
        }
    }
    return false;
}

static pid_t wait_checked(pid_t target, int *raw_status, bool *interrupted){
    *interrupted = false;
    pid_t p;
    while ((p = waitpid(target, raw_status, WUNTRACED)) < 0) {
        if (errno == EINTR) {
            if (sigint_flag) {
                sigint_flag = 0;
                *interrupted = true;
                return -1;
            }
            continue;
        }
        return -1;
    }
    return p;
}

static ProccesState record_process_result(int id, pid_t pid, int raw_status, int decoded_status){
    if (WIFSTOPPED(raw_status)) {
        SetJobPrState(id, pid, STOPPED);
    } else {
        SetJobPrState(id, pid, DONE);
    }
    SetJobPrStatus(id, pid, decoded_status);
    return UpdateJobStatus(id);
}

static int wait_all_jobs(void){
    if (wait_flag) {
        child_catcher();
    }
    while (has_running_jobs()) {
        int raw_status = 0;
        bool interrupted = false;
        pid_t p = wait_checked(-1, &raw_status, &interrupted);
        if (interrupted) {
            return 128 + SIGINT;
        }
        if (p <= 0) {
            break;
        }
        int id = FindJobWithPid(p);
        if (id > 0) {
            int st = decode_status(raw_status);
            if (record_process_result(id, p, raw_status, st) == DONE) {
                RemoveJob(id);
            }
        }
    }
    return 0;
}

static int wait_job_id(int id){
    pid_t pgid = GetPgitWithId(id);
    if (pgid <= 0) {
        return 127;
    }
    while (GetStateWithId(id) == RUNNING) {
        int raw_status = 0;
        bool interrupted = false;
        pid_t p = wait_checked(-pgid, &raw_status, &interrupted);
        if (interrupted) {
            return 128 + SIGINT;
        }
        if (p <= 0) {
            break;
        }
        int st = decode_status(raw_status);
        record_process_result(id, p, raw_status, st);
    }
    /* Сохраняем status процесса до RemoveJob, так как RemoveJob очищает запись */
    int status = GetStatusWithId(id);
    if (GetStateWithId(id) == DONE) {
        RemoveJob(id);
    }
    return (status >= 0) ? status : 0;
}

static int wait_single_pid(pid_t pid){
    int id = FindJobWithPid(pid);
    if (id > 0) {
        JobProcessArr *procs = GetProcessesWithId(id);
        if (procs) {
            for (int i = 0; i < procs->cur_index; ++i) {
                if (procs->head[i].pid == pid && procs->head[i].state == DONE) {
                    return procs->head[i].status;
                }
            }
        }
    }

    int raw_status = 0;
    bool interrupted = false;
    pid_t p = wait_checked(pid, &raw_status, &interrupted);
    if (interrupted) {
        return 128 + SIGINT;
    }
    if (p <= 0) {
        fprintf(stderr, "mysh: wait: pid %d is not a child of this shell\n", (int)pid);
        return 127;
    }

    int st = decode_status(raw_status);
    if (id > 0) {
        if (record_process_result(id, p, raw_status, st) == DONE) {
            RemoveJob(id);
        }
    }
    return st;
}

int myth_wait(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if (!argv[1]) {
        return wait_all_jobs();
    }

    int last_status = 0;
    for (int i = 1; argv[i] != NULL; ++i) {
        if (argv[i][0] == '%') {
            int id = FindJobBySpec(argv[i]);
            if (id <= 0) {
                fprintf(stderr, "mysh: wait: %s: no such job\n", argv[i]);
                last_status = 127;
                continue;
            }
            last_status = wait_job_id(id);
        } else {
            char *endptr = NULL;
            long val = strtol(argv[i], &endptr, 10);
            if (argv[i][0] == '\0' || (endptr && *endptr != '\0') || val <= 0) {
                fprintf(stderr, "mysh: wait: `%s': not a pid or valid job spec\n", argv[i]);
                last_status = 2;
                continue;
            }
            last_status = wait_single_pid((pid_t)val);
        }
        if (last_status == 128 + SIGINT) {
            return last_status;
        }
    }
    return last_status;
}
