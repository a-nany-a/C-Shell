#ifndef EXECUTE_H
#define EXECUTE_H
#include "lexer.h"

int execute(TokenList *tokens, int background);
void shell_job_control_init();
void shell_cleanup_jobs();
int shell_has_stopped_jobs();
void run_activities();
void run_resume(char *argv[], int argc);
void run_ping(char *argv[], int argc);

#endif
