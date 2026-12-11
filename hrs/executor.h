#pragma once 
#ifndef EXECUTOR_H
#define EXECUTOR_H
#include "ast.h"
#include "jobs.h"
#include "signals.h"
#include "commands.h"

#define SIZE_OF_PIPES 2
/*char is_in_pipeline :
1) 0 - false
2) 1 - pipelene
3) 2 - ERR_pipelene*/
int executer(ASTNode *ast);
int execute_node(ASTNode *ast, bool is_bg ,char is_in_pipeline);
int execute_command(ASTNode *ast, bool is_bg, char is_in_pipeline);
int execute_subshell(ASTNode *ast, bool is_bg, char is_in_pipeline);
int execute_pipeline(ASTNode *ast,bool is_bg);
int redirect(ASTNode *ast);

bool is_buildin(const char *cmd);
int exec_buildin(ASTNode *ast, bool is_bg);

void child_defaut_set(pid_t pr_pid, pid_t pr_pgid,bool is_bg);

int return_std(ASTNode* ast,int saved_stdin,int saved_stdout, int saved_stderr);
int decode_wait(pid_t pid);
///////////////////////////////////
int myth_exit(char **argv);
int myth_echo(char **argv);
int myth_cd(char **argv);
int myth_pwd(char **argv);
int myth_help(char **argv);
int myth_jobs(char **argv);
int myth_fg(char **argv);
int myth_bg(char **argv);
int myth_kill(char **argv);
int myth_wait(char **argv);
int myth_exec(char **argv);
int myth_umask(char **argv);
int myth_disown(char **argv);



#endif