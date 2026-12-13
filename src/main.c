#include "commands.h"
#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "signals.h"    
#include "executor.h"    

#define SHELL_NAME "mysh"

ShellConfig config = { .interactive = true, .dump_tokens = false, .dump_ast = false, .command_str = NULL };     
int main(int argc, char* argv[]) {
    char dir[PATH_MAX];
    if(isatty(STDIN_FILENO)){
        config.interactive = true; // в дальнейшем не будем вызывать проверку при tcsetpgrp
        config.tty = STDIN_FILENO;
    }else{
        config.interactive = false;     
        config.tty = -1;
    }
    config.dump_tokens = false;
    config.dump_ast = false;
    config.shell_status = 0;
    config.in_subshell = false;
    config.is_stp_jobs_warned = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--dump-tokens") == 0) {
            config.dump_tokens = true;
        } else if (strcmp(argv[i], "--dump-ast") == 0) {
            config.dump_ast = true;
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            config.tty = -1;
            config.command_str = argv[++i];
            config.interactive = false;
        }
    }
    TokenArray *head = NULL;
    ASTNode *root = NULL;
    char *text_of_input ;
    int res;
    if(!(config.dump_ast || config.dump_tokens)){
        init_shell_signals();
    }
    while(1){    
        if(wait_flag)
            child_catcher();
        
        if(config.interactive){
            write(STDERR_FILENO,"mysh",4);
            if (getcwd(dir, sizeof(dir)) != NULL) {
                write(STDERR_FILENO,":",1);
                write(STDERR_FILENO,dir, strlen(dir));
            }
            write(STDERR_FILENO,"$ ", 2);
        }
        config.shell_status = 0;
        if(config.command_str){
            text_of_input = strdup(config.command_str);
        }else{
            text_of_input = read_input(0);
        }

        if (text_of_input == NULL) {
            if(sigint_flag){ //если через ctrl-c то ввод не закончился
                sigint_flag = 0;
                continue;
            }
            term_alarm();
            free_jobs_array();
            exit(config.last_status);                    // EOF \Ctrl-D         
        }
        head = tokenize_cycle(&text_of_input);
        if(text_of_input)
            free(text_of_input);        
        
        if(head == NULL){   
            if(config.shell_status == 2){ //если ошибка то сохраняем статус и выход\продолжение
                config.last_status = 2;
                if(config.interactive){
                    continue;
                }
                free_jobs_array();
                exit(2);
            }else{
                if(sigint_flag){ //если через ctrl-c то ввод не закончился
                    sigint_flag = 0;
                    continue;
                }
                if(!config.command_str)  // проверка на -с
                    continue;
                free_jobs_array();
                exit(config.last_status);
            }
        }
        if(config.dump_tokens){
            print_tokens(head);
            if(!config.dump_ast){ //если есть dump ast то продожаем
                free_tokens(head);
                if(config.command_str == NULL){ //значит без флага -c
                    continue; //без exec по тз
                }else{
                    free_jobs_array();
                    return 0;
                }
            }
        }

        root = parse_cycle(&head);
        free_tokens(head);
        if(root == NULL){
            if(sigint_flag){ //если через ctrl-c то ввод не закончился
                sigint_flag = 0;
                continue;
            }
            if(config.shell_status == 2){ //если ошибка то сохраняем статус и выход\продолжение
                config.last_status = 2;
                if(config.interactive){
                    continue;
                }
                free_jobs_array();
                exit(2);
            }else{
                if(!config.command_str)  // проверка на -с
                    continue;
                free_jobs_array();
                exit(config.last_status);
            }
        }
        if(config.dump_ast){
            print_ast(root, 0);
            free_ast(root);
            if(config.command_str == NULL){ //значит без флага -c
                continue; //без exec по тз
            }else{
                free_jobs_array();
                return 0;
            }
        }
        res = executer(root);
        free_ast(root);
        

        if(config.shell_status == 3){
            free_jobs_array();
            exit(3);
        }
        config.last_status = res;
        
        if(config.command_str){
            free_jobs_array();
            return config.last_status;    
        }
    }

    return 0;   
}
