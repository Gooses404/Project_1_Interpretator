#pragma once
#ifndef SIGNALS_H
#define SIGNALS_H
#include <signal.h>
#include "commands.h"
#include "jobs.h"


void init_shell_signals();
void reset_child_signals();


void sigint_handler(int sig);
void sigchld_handler(int sig);
// void sigquit_handler(int sig);
// void sigtstp_handler(int sig);
// void sigttin_handler(int sig);
// void sigttou_handler(int sig);

int child_catcher();

int parse_signal(const char *str);
#endif