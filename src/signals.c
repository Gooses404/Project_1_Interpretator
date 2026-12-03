#include "signals.h"

volatile sig_atomic_t wait_flag = 0; 
volatile sig_atomic_t sigint_flag = 0; 

void init_shell_signals(){
    struct sigaction sig = {0};
    sig.sa_handler = sigint_handler;
    sigemptyset(&sig.sa_mask);      // Не блокировать доп сигналы во время работы
    sig.sa_flags = 0;      // Перезапускать прерванные системные вызовы
    sigaction(SIGINT,&sig,NULL);
    sig.sa_handler = sigchld_handler;
    sig.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sig, NULL);

}
void reset_child_signals(){
    struct sigaction sig = {0};
    sig.sa_handler = SIG_DFL;
    sigaction(SIGINT, &sig, NULL);
    sigaction(SIGCHLD, &sig, NULL);

}   
void sigint_handler(int sig) {
    sigint_flag = 1;
    //write(STDOUT_FILENO,"KILL",4);
    return;
}
void sigchld_handler(int sig) {
    wait_flag++;
    //write(STDOUT_FILENO,"KILL",4);
    return;
}
int child_catcher(){
    int raw_status = 0;
    int tmp = waitpid(-1, &raw_status, WNOHANG | WUNTRACED);
    if(tmp < 1)
        return 1;
    
    return decode_status(raw_status);

}