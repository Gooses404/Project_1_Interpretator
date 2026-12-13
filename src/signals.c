#include "signals.h"

volatile sig_atomic_t wait_flag = 0; 
volatile sig_atomic_t sigint_flag = 0; 

void init_shell_signals(){
    struct sigaction sig = {0};
    sigemptyset(&sig.sa_mask);      // Не блокировать доп сигналы во время работы
    sig.sa_handler = sigchld_handler;
    sig.sa_flags = SA_RESTART; // Перезапускать прерванные системные вызовы
    sigaction(SIGCHLD, &sig, NULL);
    
    if(config.interactive){
        sig.sa_handler = sigint_handler;
        sig.sa_flags = 0;      
        sigaction(SIGINT,&sig,NULL);
        const int ignored_signals[] = { SIGQUIT, SIGTSTP, SIGTTIN, SIGTTOU };
        sig.sa_handler = SIG_IGN;
        for (size_t i = 0; i < sizeof(ignored_signals) / sizeof(ignored_signals[0]); ++i) {
            sigaction(ignored_signals[i], &sig, NULL);
        }
        setpgid(0, 0); 
        tcsetpgrp(config.tty, getpgrp());
    }

}
void reset_child_signals(){
    struct sigaction sig = {0};
    sigemptyset(&sig.sa_mask);
    sig.sa_handler = SIG_DFL;
    const int signals_to_reset[] = { SIGINT, SIGCHLD, SIGQUIT, SIGTSTP, SIGTTIN, SIGTTOU };
    for (size_t i = 0; i < sizeof(signals_to_reset) / sizeof(signals_to_reset[0]); ++i) {
        sigaction(signals_to_reset[i], &sig, NULL);
    }

}   
void sigint_handler(int sig) {
    int saved_errno = errno;
    sigint_flag = 1;
    (void)sig;
    errno = saved_errno;
    return;
}
void sigchld_handler(int sig) {
    int saved_errno = errno;
    wait_flag++;
    (void)sig;
    //write(STDOUT_FILENO,"KILL",4);
    errno = saved_errno;
    return;
}

int child_catcher(){
    int raw_status = 0;
    int tmp = 0;
    while ((tmp = waitpid(-1, &raw_status, WNOHANG | WUNTRACED)) > 0){
        if(tmp < 1)
            return 1;
        int id = FindJobWithPid(tmp);
    
        if(WIFSTOPPED(raw_status)){
            SetJobPrState(id,tmp,STOPPED);
        }else{
            SetJobPrState(id,tmp,DONE);
        }
        SetJobPrStatus(id,tmp,decode_status(raw_status));
        if(UpdateJobStatus(id) == DONE){
            PrintDoneJobMsg(id);
            RemoveJob(id);
        }
    }
    wait_flag = 0;
    return decode_status(raw_status);

}

int parse_signal(const char *str){
    if (!str || str[0] == '\0') {
        return -1;
    }
    dict sig_dict[] = {
        {"TERM", NULL, SIGTERM},
        {"KILL", NULL, SIGKILL},
        {"INT",  NULL, SIGINT},
        {"STOP", NULL, SIGSTOP},
        {"TSTP", NULL, SIGTSTP},
        {"CONT", NULL, SIGCONT},
        {"QUIT", NULL, SIGQUIT},
        {"HUP",  NULL, SIGHUP},
        {"USR1", NULL, SIGUSR1},
        {"USR2", NULL, SIGUSR2},
        {"ALRM", NULL, SIGALRM},
        {"PIPE", NULL, SIGPIPE},
        {"ABRT", NULL, SIGABRT},
    };
    const char *start_ptr = str; 
    if(strncmp(str, "SIG", 3) == 0){
        start_ptr = (str + 3);
    }
    for (size_t i = 0; i < sizeof(sig_dict) / sizeof(sig_dict[0]); ++i) {
        if (strcmp(start_ptr, sig_dict[i].name) == 0) {
            return sig_dict[i].ival;
        }
    }
    char *endptr = NULL;
    long val = strtol(str, &endptr, 10);
    if (endptr && *endptr == '\0' && val >= 0 && val <= 64) {
        return (int)val;
    }
    return -1;
}



