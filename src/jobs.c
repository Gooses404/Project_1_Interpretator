#include "jobs.h"
static JobArr *Table;
int prev_job_id = 0 , current_job_id = 0; //для + -  
JobArr *CreateJobArray(){
    Table = malloc(sizeof(JobArr));
    Table->head = malloc(sizeof(Job) * JOB_TABLE_INITIAL_SIZE); 
    Table->cur_index = 0;
    Table->cur_size = JOB_TABLE_INITIAL_SIZE;
    return Table; 
}
//id - для того чтобы получить айди по указателю а не задать его
JobArr* AddJob(pid_t pgit, pid_t *pr_pids, int pr_count, char* command ,int *id){
    int index;
    if(Table == NULL){
        CreateJobArray();
    }
    // проверяем не освободился ли индес меньше
    for(index = 0 ; index < Table->cur_index ; ++index){
        if(Table->head[index].pgid == -1)
            break;
    }
    if(Table->cur_index >= Table->cur_size){
        Table->cur_size *= 2;
        Table->head = Resize_Job_Array(Table->cur_size);
    }
    if(index == Table->cur_index){
        Table->cur_index++;
    }
    *id = index + 1;
    Job *new_job = &(Table->head[index]) ;  //Изменяем сущ работу из массива
    //если добавили в конец то двигаем конец массива
    new_job->pgid = pgit;
    new_job->command = command;
    new_job->status = -1;
    new_job->id = index + 1;
    new_job->state = RUNNING;
    new_job->processes = NULL;

    prev_job_id = current_job_id; 
    current_job_id = index + 1;
    for(int i = 0 ; i < pr_count ; ++i){
        new_job->processes = AddJobProcess(new_job->processes ,pr_pids[i]);
    }
    if(config.interactive){
        fprintf(stdout,"[%d] %d\n",id,pgit);
        fflush(stdout);
    }
    return Table;
}

JobProcessArr *AddJobProcess(JobProcessArr *arr, pid_t pid){
    if(arr == NULL){
        arr = CreateJobProcessArray();
    }
    if(arr->cur_index >= arr->cur_size){
        arr->cur_size *=2;
        arr->head = Resize_JobProcess_Array(arr, arr->cur_size);
    }
    JobProcess *proc = &(arr->head[arr->cur_index++]);
    proc->pid = pid;
    proc->state = RUNNING;
    proc->status = -1;
    return arr;
}
int RemoveJob(int id){
    if(!Table || id - 1 >= Table->cur_index || id <= 0){
        return 1;
    }

    Job *job = &Table->head[id - 1];
    
    free(job->command);
    free_jobprocess_array(job->processes);
    job->processes = NULL;
    job->command = NULL;
    job->id = 0;
    job->pgid = -1;
    // Если удалили послединй то уменьшаем cur_index 
    if(Table->cur_index > 0 && Table->head[Table->cur_index - 1 ].pgid == -1){
        Table->cur_index--;
    }
    if(current_job_id == id){
        current_job_id = prev_job_id;
        prev_job_id = 0;
    }
    if(prev_job_id == id){
        prev_job_id = 0;
    }
    return id;
}

JobProcessArr *CreateJobProcessArray(){
    JobProcessArr *arr = malloc(sizeof(JobProcessArr));
    if (arr == NULL) {
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    arr->head = malloc(sizeof(JobProcess) * JOB_PROCESS_INITIAL_SIZE);
    if (arr->head == NULL) {
        free(arr);
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    arr->cur_index = 0;
    arr->cur_size = JOB_PROCESS_INITIAL_SIZE;
    return arr;
}

JobProcess *CreateJobProcess(pid_t pid){
    JobProcess *proc = malloc(sizeof(JobProcess));
    if (proc == NULL) {
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    proc->pid = pid;
    proc->state = RUNNING;
    proc->status = -1;
    return proc;
}
// [1]   Running                    sleep 20 && echo a &
// [1]+  Done                       > ls
//[id]+__STATUS_ _ _ _ _ _ _ _ _ _ _COMMAND (статус начинается на 3 символе от индекса , комманда на 30 от начала статуса )
void print_jobs(){
    if(!Table )
        return;
    if(!Table->head )
        return;
    
    Job * cur_job ;
    for(int i = 0; i < Table->cur_index; i++){
        if(Table->head[i].pgid != -1){
            cur_job = &Table->head[i];
            fprintf(stdout,"[%d]",cur_job->id);
            fflush(stdout);
            if(i + 1 == prev_job_id ){
                write(STDOUT_FILENO,"-",1);
            }else if(i + 1 == current_job_id){
                write(STDOUT_FILENO,"+",1);
            }else{
                write(STDOUT_FILENO," ",1);

            }
            write(STDOUT_FILENO,"  ",2);
            switch (cur_job->state)
            {
            case RUNNING:
                write(STDOUT_FILENO,"Running",7);
                break;
            case STOPPED:
                write(STDOUT_FILENO,"Stopped",7);
                break;
            case DONE:
                write(STDOUT_FILENO,"Done   ",7);
                break;
            default:
                break;
            }
            write(STDOUT_FILENO,"                     ",21);
            write(STDOUT_FILENO,cur_job->command,strlen(cur_job->command));
            write(STDOUT_FILENO,"\n",1);
            
        }

    }

}
int SetJobStatus(int id,ProccesState pr_state){
    if(!Table || id - 1 >= Table->cur_index || id <= 0){
        return 1;
    }

    Table->head[id - 1].state = pr_state;
    return 0;
}
int SetJobPrStatus(int id, pid_t pr_pid,ProccesState pr_state){
    if(!Table || id - 1 >= Table->cur_index || id <= 0 
    ||!Table->head[id-1].processes){
        return 1;
    }
    //ищем по пиду среди процессов работы
    for(int i = 0 ; i < Table->head[id-1].processes->cur_index ; ++i){
        if(Table->head[id-1].processes->head[i].pid == pr_pid){
            Table->head[id-1].processes->head[i].state = pr_state;
            return 0;
        }
    }
    return 1;
}
ProccesState UpdateJobStatus(int id){
    if(!Table || id - 1 >= Table->cur_index || id <= 0 
    ||!Table->head[id-1].processes){
        return ERROR;
    }
    bool is_stp = false;
    int done_count;
    //ищем по пиду среди процессов работы
    for(int i = 0 ; i < Table->head[id-1].processes->cur_index ; ++i){
        switch(Table->head[id-1].processes->head[i].state){
            case DONE:
                ++done_count;
                break;
            case STOPPED:
                is_stp = true;
                break;
            default:
                break;
        }
    }
    if(is_stp){
        Table->head[id - 1].state = STOPPED;
    }else if(done_count == Table->head[id-1].processes->cur_index){ // каждая команда закончена
        Table->head[id - 1].state = DONE;
    }
    return Table->head[id - 1].state;
}
// возвращает id работы в которой есть процесс с заданым pid и 0 при ошибке
int FindJobWithPid(pid_t pr_pid){
     if(!Table )
        return 0;
    if(!Table->head){
        return 0;
    }
    for(int i = 0 ; i < Table->cur_index ; ++i){
        if(!Table->head[i].processes ||!Table->head[i].processes->head){
            return 0;
        }
        for(int j = 0 ; j < Table->head[i-1].processes->cur_index ; ++i){
            if(Table->head[i].processes->head[j].pid == pr_pid){
                return i + 1;
            }
        }
    }

    return 0;

}


void free_jobs_array(){
    if(!Table )
        return;
    if(!Table->head )
        return;
    for(int i = 0;i < Table->cur_index;i++){
        free(Table->head[i].command);
        free_jobprocess_array(Table->head[i].processes);
    }
    free(Table->head);
    free(Table);
    Table = NULL;
}

void free_jobprocess_array(JobProcessArr *arr){
    if(arr == NULL)
        return;
    // for(int i ;i < arr->cur_index; i++){
    //     free(Table->head[i].command);
    //     free_jobprocess_array(Table->head[i].processes);
    // }
    free(arr->head);
    free(arr);
}

Job* Resize_Job_Array(int size){
    Job* new_head = (Job*)realloc(Table->head, size * sizeof(Job));
    if (new_head == NULL) {    
        free(Table->head);
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    return new_head;
}
JobProcess *Resize_JobProcess_Array(JobProcessArr *arr,int size){
    JobProcess* new_head = (JobProcess*)realloc(arr->head, size * sizeof(JobProcess));
    if (new_head == NULL) {    
        free(arr->head);
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    return new_head;
}
