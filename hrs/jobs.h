#pragma once
#ifndef JOBS_H
#define JOBS_H

#include "commands.h"
#include "ast.h"
#define JOB_TABLE_INITIAL_SIZE 8
#define JOB_PROCESS_INITIAL_SIZE 4

typedef enum ProccesState{
    RUNNING,
    STOPPED,
    DONE,
    ERROR, //чтобы UpdateJobStatus возвращал его при ошибке
}ProccesState;

typedef struct JobProcess{
    pid_t pid;
    ProccesState state;
    int status;
}JobProcess;

typedef struct JobProcessArr{
    JobProcess *head;
    int cur_index;
    int cur_size;
}JobProcessArr;

typedef struct Job{
    int id;
    pid_t pgid;
    JobProcessArr* processes;
    ProccesState state;
    int status;
    char *command;
}Job;

typedef struct JobArr{
    Job *head;
    int cur_index;
    int cur_size;
}JobArr;

JobArr *CreateJobArray();
Job *Resize_Job_Array(int size);

void free_jobs_array();
/////////////////////////
int AddJob(pid_t pgit, pid_t *pr_pids , int pr_count, char* command);
int AddSTPJob(pid_t pgit, pid_t *pr_pids , int pr_count, ASTNode *ast);

int RemoveJob(int id);

void PrintAddJobMsg(int id);
void PrintSTPJobMsg(int id);
void PrintDoneJobMsg(int id);

int SetJobStatus(int id,int pr_status);
int SetJobPrState(int id, pid_t pr_pid,ProccesState pr_state);
int SetJobPrStatus(int id, pid_t pr_pid,int pr_status);
ProccesState UpdateJobStatus(int id);

const char * GetCommandWithId(int id);
JobProcessArr* GetProcessesWithId(int id);
pid_t GetPgitWithId(int id);
int GetStatusWithId(int id);
int GetStateWithId(int id);

int GetJobsCount();
int RunningJobCount();
int StoppedJobCount();
int DonePrJobsCount(int id);


int FindJobWithPid(pid_t pr_pid);
int FindJobBySpec(const char *spec);
int SetCurJob(int id);
int SetPrevJob(int id);
///////////////////////
JobProcessArr *CreateJobProcessArray();
JobProcessArr *AddJobProcess(JobProcessArr *arr , pid_t pid);

void print_jobs();

JobProcess *Resize_JobProcess_Array(JobProcessArr *arr,int size);
JobProcess * CreateJobProcess(pid_t pid);
void free_jobprocess_array(JobProcessArr *arr);

void term_alarm();

#endif