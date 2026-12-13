#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <signal.h>
#include <error.h>
#include <errno.h>
#include <termios.h>
#include <sys/wait.h>
#include "lexer.h"
#include "ast.h"
/*
shell_status = -5 - не нужно возвращать перенаправления
shell_status = -4 - требуется дочитка для парсера
shell_status = -3 - требуется дочитка для лексера
shell_status = -2 - wait принял остановленную команду и ее нужно добавить в список работ
shell_status = -1 - должны выйти для команды exit
shell_status = 2 - критическая ошибка на уровне парсинга\ лексинга
shell_status = 3 - критическая ошибка на уровне выполнения 

in_subshell - указывает является ли процесс дочерним или внуком
*/
typedef struct {
    bool interactive; 
    bool in_subshell;      
    bool dump_tokens;         
    bool dump_ast;    
    int tty;
    int shell_status;
    int last_status;
    const char *command_str;
    bool is_stp_jobs_warned;
} ShellConfig;
extern ShellConfig config;

typedef struct {//словарь
    const char *name;
    const char *val;
    int ival;
}dict;

extern volatile sig_atomic_t sigint_flag; 
extern volatile sig_atomic_t wait_flag; 


#define SIZE_OF_BUF 16
#define SIZE_OF_TEXT_OF_INPUT 100

#define PATH_MAX 4096 
int decode_status(int raw_status);


char* Resize_char(char* input, int size);

char* read_input(int fd);
char* read_input_line(int fd);
char *merge_input_strings(char *s1, char *s2 );
TokenArray* tokenize_cycle(char **text_of_input_ptr);
ASTNode* parse_cycle(TokenArray **head_ptr);
void reader_test_mode();

//////////////////////
//void myth_print_error(int errnum);
#endif
