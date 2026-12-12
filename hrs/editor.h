#pragma once
#ifndef EDITOR_H
#define EDITOR_H
#include "commands.h"
void enable_raw_mode(); 
void disable_raw_mode();

char *read_interactive_line();

ssize_t read_byte(char *out);
int handle_escape_ltr(int *pos, int bytes_read);

#endif