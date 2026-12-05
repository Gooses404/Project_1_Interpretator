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
    sigint_flag = 1;
    //write(STDOUT_FILENO,"KILL",4);
    return;
}
void sigchld_handler(int sig) {
    wait_flag++;
    (void)sig;
    //write(STDOUT_FILENO,"KILL",4);
    return;
}
// void sigquit_handler(int sig) {
//     (void)sig;
//     return;
// }
// void sigtstp_handler(int sig) {
//     (void)sig;
//     return;
// }
// void sigttin_handler(int sig) {
//     (void)sig;
//     return;
// }
// void sigttou_handler(int sig) {
//     (void)sig;
//     return;
// }
int child_catcher(){
    int raw_status = 0;
    int tmp = waitpid(-1, &raw_status, WNOHANG | WUNTRACED);
    if(tmp < 1)
        return 1;
    int id = FindJobWithPid(tmp);

    if(WIFSTOPPED(raw_status)){
        SetJobPrStatus(id,tmp,STOPPED);
    }else{
        SetJobPrStatus(id,tmp,DONE);
    }
    if(UpdateJobStatus(id) == DONE){
        RemoveJob(id);
    }
    wait_flag--;
    return decode_status(raw_status);

}