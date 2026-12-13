#include <stdio.h>
#include <sys/stat.h>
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
    if(StoppedJobCount() != 0 && !config.is_stp_jobs_warned){
        fprintf(stderr,"mysh: exit: There are stopped jobs\n");
        config.is_stp_jobs_warned = true;
        return -1;
    }
    // if(config.interactive)
    //     write(STDOUT_FILENO,"logout\n",7);
    char *check = NULL;
    
    if (!argv || !argv[1]) {
        return config.last_status;
    }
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
        return 2; //поведение bash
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
    {"cd",     "cd [dir]    - смена каталога ~ рабочей директории\n", 0},
    {"pwd",    "pwd         - вывод текущего каталога\n", 0},
    {"echo",   "echo [-n][аргументы] - вывод аргументов\n", 0},
    {"help",   "help [name] - справка по встроенным командам\n", 0},
    {"exit",   "exit [code] - завершение работы интерпретатора\n", 0},
    {"jobs",   "jobs        - список заданий\n", 0},
    {"fg",     "fg [%n]     - перевод задания на передний план\n", 0},
    {"bg",     "bg [%n]     - продолжение остановленного задания в фоне\n", 0},
    {"wait",   "wait [pid|%n] - ожидание завершения заданий\n", 0},
    {"kill",   "kill [-s SIG |-SIG] pid - отправка сигнала процессу или заданию\n", 0},
    {"exec",   "exec [cmd [args]]- замена текущего процесса командой\n", 0},
    {"umask",  "umask [mask]     - вывод или установка маски создания файлов\n", 0},
    {"disown", "disown [-a | %n] - удаление задания из таблицы оболочки\n", 0},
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
//1 при ошибке
int myth_fg(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if (wait_flag)
        child_catcher();
    int id = FindJobBySpec(argv[1]);
    pid_t tmp_pid = 0, pr_pgid = GetPgitWithId(id);
    if(id <= 0 || pr_pgid <= 0){
        fprintf(stderr, "mysh: fg: %s: no such job\n", argv[1] ? argv[1] : "current");
        return 1;
    }
    JobProcessArr* processes = GetProcessesWithId(id);
    if(!processes || !processes->head || processes->cur_index <= 0){
        fprintf(stderr, "mysh: fg: %s: no such job\n", argv[1] ? argv[1] : "current");
        return 1;
    }

    //выставляем вручную каждому живому процессу статус RUNNING и считаем сколько ждать
    int n = 0;
    for(int i = 0; i < processes->cur_index; i++){
        if(processes->head[i].state != DONE){
            processes->head[i].state = RUNNING;
            ++n;
        }
    }
    UpdateJobStatus(id);

    const char *cmd = GetCommandWithId(id);
    fprintf(stdout, "%s\n", cmd ? cmd : "");
    fflush(stdout);

    tcsetpgrp(config.tty, pr_pgid);
    kill(-pr_pgid, SIGCONT); // продолжаем процесс

    int tmp_status = 0, raw_status = 0;
    for(int i = 0; i < n; i++){
        raw_status = 0;
        tmp_pid = waitpid(-pr_pgid, &raw_status, WUNTRACED);
        while(tmp_pid < 0 && errno == EINTR){
            raw_status = 0;
            tmp_pid = waitpid(-pr_pgid, &raw_status, WUNTRACED);
        }
        if(tmp_pid <= 0){
            break;
        }
        int st = decode_status(raw_status);
        if(WIFSTOPPED(raw_status)){
            SetJobPrState(id, tmp_pid, STOPPED);
            SetJobPrStatus(id, tmp_pid, st);
            tmp_status = st;
            config.shell_status = -2;
        }else{
            SetJobPrState(id, tmp_pid, DONE);
            SetJobPrStatus(id, tmp_pid, st);
        }
    }
    tcsetpgrp(config.tty, getpgrp());//возвращаем терминал

    UpdateJobStatus(id);
    if(config.shell_status == -2 || GetStateWithId(id) == STOPPED){
        SetCurJob(id);
        config.shell_status = 0;
        PrintSTPJobMsg(id);
        return (tmp_status > 0) ? tmp_status : (128 + SIGTSTP);
    }

    int status = GetStatusWithId(id);
    RemoveJob(id);
    return (status >= 0) ? status : 0;
}
//Может выполняться только при config.interactive == true и config.in_subshell == false
int myth_bg(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    int id = FindJobBySpec(argv[1]);
    if(id == 0)
        return 1;
    JobProcessArr* processes= GetProcessesWithId(id);
    //выставляем вручную каждому процессу статус 
    for(int i = 0 ;i < processes->cur_index ; i++){
        if(processes->head[i].state == STOPPED)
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
            if (id <= 0 || pgid <= 0) {
                write(STDERR_FILENO, "mysh: kill: ", 12);
                write(STDERR_FILENO, argv[i], strlen(argv[i]));
                write(STDERR_FILENO, ": no such job\n", 14);
                ret = 1;
                continue;
            }
            if (config.interactive && !config.in_subshell) {
                if (kill(-pgid, sig) != 0) {
                    fprintf(stderr, "mysh: kill: (%d) - %s\n", (int)-pgid, strerror(errno));
                    fflush(stderr);
                    ret = 1;
                }
            } else {
                JobProcessArr *procs = GetProcessesWithId(id);
                if (!procs || !procs->head) {
                    write(STDERR_FILENO, "mysh: kill: ", 12);
                    write(STDERR_FILENO, argv[i], strlen(argv[i]));
                    write(STDERR_FILENO, ": no such job\n", 14);
                    ret = 1;
                    continue;
                }
                for (int j = 0; j < procs->cur_index; ++j) {
                    if (procs->head[j].state != DONE && procs->head[j].pid > 0) {
                        if (kill(procs->head[j].pid, sig) != 0) {
                            fprintf(stderr, "mysh: kill: (%d) - %s\n",
                                    (int)procs->head[j].pid, strerror(errno));
                            fflush(stderr);
                            ret = 1;
                        }
                    }
                }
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


int myth_wait(char **argv){
    if (!argv || !argv[0]) {
        return 1;
    }
    if (!argv[1]) { // ждем все работы
        if (wait_flag) {
            child_catcher();
        }
        while (RunningJobCount() > 0) {
            int raw_status = 0;
            pid_t pr_pid = waitpid(-1, &raw_status, WUNTRACED);
            if (pr_pid < 0) {
                if (errno == EINTR) {
                    if (sigint_flag) {
                        sigint_flag = 0;
                        return 128 + SIGINT; // по тз
                    }
                    continue;
                }
                break;
            }
            int id = FindJobWithPid(pr_pid);
            if (id > 0) {
                int st = decode_status(raw_status);
                if(WIFSTOPPED(raw_status)){
                    SetJobPrState(id, pr_pid, STOPPED);
                }else{
                    SetJobPrState(id, pr_pid, DONE);
                }
                SetJobPrStatus(id, pr_pid, st);
                if (UpdateJobStatus(id) == DONE) {
                    PrintDoneJobMsg(id);
                    RemoveJob(id);
                }
            }
        }
        return 0;
    }

    int last_status = 0;
    for (int i = 1; argv[i] != NULL; ++i) { // смотрим каждый аргумент
        if (argv[i][0] == '%') {
            int id = FindJobBySpec(argv[i]);
            pid_t pgid = GetPgitWithId(id);
            if (pgid <= 0) {
                fprintf(stderr, "mysh: wait: %s: no such job\n", argv[i]);
                last_status = 127;
                continue;
            }
            JobProcessArr *procs = GetProcessesWithId(id);
            int proc_idx = 0;
            while (GetStateWithId(id) == RUNNING) {
                pid_t target = -pgid;
                if (!config.interactive || config.in_subshell) {
                    while (procs && proc_idx < procs->cur_index &&
                           procs->head[proc_idx].state != RUNNING) {
                        ++proc_idx;
                    }
                    if (!procs || proc_idx >= procs->cur_index) {
                        break;
                    }
                    target = procs->head[proc_idx].pid;
                }
                int raw_status = 0;
                pid_t p = waitpid(target, &raw_status, WUNTRACED);
                if (p < 0) {
                    if (errno == EINTR) {
                        if (sigint_flag) {
                            sigint_flag = 0;
                            return 128 + SIGINT;
                        }
                        continue;
                    }
                    if (target > 0) {
                        ++proc_idx;
                        continue;
                    }
                    break;
                }
                int st = decode_status(raw_status);
                SetJobPrState(id, p, WIFSTOPPED(raw_status) ? STOPPED : DONE);
                SetJobPrStatus(id, p, st);
                UpdateJobStatus(id);
            }
            //  Сохраняем status процесса до RemoveJob, так как RemoveJob очищает запись 
            int status = GetStatusWithId(id);
            if (GetStateWithId(id) == DONE) {
                PrintDoneJobMsg(id);
                RemoveJob(id);
            }
            last_status = (status >= 0) ? status : 0;
        } else {
            char *endptr = NULL;
            long val = strtol(argv[i], &endptr, 10);
            if (argv[i][0] == '\0' || (endptr && *endptr != '\0') || val <= 0) {
                fprintf(stderr, "mysh: wait: `%s': not a pid or valid job spec\n", argv[i]);
                last_status = 2;
                continue;
            }
            pid_t pid = (pid_t)val;
            int id = FindJobWithPid(pid);
            bool already_done = false;
            if (id > 0) {
                JobProcessArr *procs = GetProcessesWithId(id);
                if (procs) {
                    for (int j = 0; j < procs->cur_index; ++j) {
                        if (procs->head[j].pid == pid && procs->head[j].state == DONE) {
                            last_status = procs->head[j].status;
                            already_done = true;
                            break;
                        }
                    }
                }
            }
            if (already_done) {
                continue;
            }

            int raw_status = 0;
            pid_t p;
            while ((p = waitpid(pid, &raw_status, WUNTRACED)) < 0) {
                if (errno == EINTR) {
                    if (sigint_flag) {
                        sigint_flag = 0;
                        return 128 + SIGINT;
                    }
                    continue;
                }
                break;
            }
            if (p <= 0) {
                fprintf(stderr, "mysh: wait: pid %d is not a child of this shell\n", (int)pid);
                last_status = 127;
                continue;
            }
            int st = decode_status(raw_status);
            if (id > 0) {
                SetJobPrState(id, p, WIFSTOPPED(raw_status) ? STOPPED : DONE);
                SetJobPrStatus(id, p, st);
                if (UpdateJobStatus(id) == DONE) {
                    PrintDoneJobMsg(id);
                    RemoveJob(id);
                }
            }
            last_status = st;
        }
    }
    return last_status;
}

int myth_exec(char **argv){
    config.shell_status = -5; //не сбрасываем перенапраления
    if(!argv || !argv[0]){
        return 1;
    }
    if(!argv[1]){
        return 0;
    }

    reset_child_signals();
    execvp(argv[1], &argv[1]);
    config.shell_status = 0; //сбрасываем перенаправления
    if(!config.interactive)
        config.shell_status = -1; //выходим если неинтерактивный
    int err = errno;
    init_shell_signals();
    fprintf(stderr, "mysh: exec: %s: %s\n", argv[1], strerror(err));
    if(err == ENOENT){
        return 127;
    }
    return 126;
}

int myth_umask(char **argv){
    if(!argv || !argv[0]){
        return 1;
    }
    if(!argv[1]){
        mode_t mask = umask(0);
        umask(mask);
        fprintf(stdout, "%04o\n",mask); //4-значный восьмеричный вид
        fflush(stdout);
        return 0;
    }

    char *check = NULL;
    long val = strtol(argv[1], &check, 8); // приводим строку к восьмеричному числу
    if((check && *check != '\0')
     || argv[1][0] == '\0'
     || val < 0 || val > 0777){
        fprintf(stderr, "mysh: umask: %s: octal number out of range\n", argv[1]);
        return 1;
    }

    if(argv[2]){
        fprintf(stderr, "mysh: umask: too many arguments\n");
        return 1;
    }

    umask((mode_t)val);
    return 0;
}

int myth_disown(char **argv){
    if(!argv || !argv[0]){
        return 1;
    }
    if(!argv[1]){
        int id = FindJobBySpec(NULL);
        if(id <= 0 || GetPgitWithId(id) <= 0){
            fprintf(stderr, "mysh: disown: current: no such job\n");
            return 1;
        }
        PrintDoneJobMsg(id);
        RemoveJob(id);
        return 0;
    }

    if(strcmp(argv[1], "-a") == 0){
        if(argv[2]){
            fprintf(stderr, "mysh: disown: too many arguments\n");
            return 1;
        }
        for(int id = GetJobsCount(); id >= 1; --id){ 
            if(GetPgitWithId(id) > 0){
                PrintDoneJobMsg(id);
                RemoveJob(id);
            }
        }
        return 0;
    }

    int ret = 0;
    for(int i = 1; argv[i] != NULL; ++i){
        int id = FindJobBySpec(argv[i]);
        if(id <= 0 || GetPgitWithId(id) <= 0){
            fprintf(stderr, "mysh: disown: %s: no such job\n", argv[i]);
            ret = 1;
            continue;
        }
        PrintDoneJobMsg(id);
        RemoveJob(id);
    }
    return ret;
}
