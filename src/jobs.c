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
int AddJob(pid_t pgit, pid_t *pr_pids, int pr_count, char* command){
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
    int id = index + 1;
    Job *new_job = &(Table->head[index]) ;  //Изменяем сущ работу из массива
    //если добавили в конец то двигаем конец массива
    new_job->pgid = pgit;
    new_job->command = command;
    new_job->status = -1;
    new_job->id = id;
    new_job->state = RUNNING;
    new_job->processes = NULL;

    prev_job_id = current_job_id; 
    current_job_id = id;
    for(int i = 0 ; i < pr_count ; ++i){
        new_job->processes = AddJobProcess(new_job->processes ,pr_pids[i]);
    }
    return id;
}

// Добавляет работу в таблицу если процесс был остановлен проверка через config.shell_status == -2
int AddSTPJob(pid_t pgit, pid_t *pr_pids , int pr_count, ASTNode *ast){
    int id = 0;
    if(config.shell_status == -2){
        id = AddJob(pgit, pr_pids, pr_count, ast_to_command(ast));
        SetJobStatus(id,STOPPED);        
        config.shell_status = 0;
    }
    return id;
    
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
        return -1;
    }

    Job *job = &Table->head[id - 1];
    int status = job->status;
    free(job->command);
    free_jobprocess_array(job->processes);
    job->processes = NULL;
    job->command = NULL;
    job->id = 0;
    job->pgid = -1;
    // Если удалили послединий то уменьшаем cur_index 
    while(Table->cur_index > 0 && Table->head[Table->cur_index - 1 ].pgid == -1){
        Table->cur_index--;
    }
    if(current_job_id == id){
        current_job_id = prev_job_id;
        prev_job_id = 0;
    }
    if(prev_job_id == id){
        prev_job_id = 0;
    }
    
    return status;
}

// [1]   Running                    sleep 20 && echo a &
// [1]+  Done                       > ls
//[id]+__STATUS_ _ _ _ _ _ _ _ _ _ _COMMAND (статус начинается на 3 символе от индекса , комманда на 30 от начала статуса )
void print_jobs(){
    if(!Table || !Table->head)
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
int SetJobStatus(int id,int pr_status){
    if(!Table || id - 1 >= Table->cur_index || id <= 0){
        return 1;
    }
    Table->head[id - 1].state = pr_status;
    return 0;
}

int SetJobPrState(int id, pid_t pr_pid,ProccesState pr_state){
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

int SetJobPrStatus(int id, pid_t pr_pid,int pr_status){
    if(!Table || id - 1 >= Table->cur_index || id <= 0 
        ||!Table->head[id-1].processes){
        return 1;
    }
    //ищем по пиду среди процессов работы
    for(int i = 0 ; i < Table->head[id-1].processes->cur_index ; ++i){
        if(Table->head[id-1].processes->head[i].pid == pr_pid){
            Table->head[id-1].processes->head[i].status = pr_status;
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
        int done_count = 0;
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
        //ставим работе статус последнего процесса
        Table->head[id - 1].status = Table->head[id-1].processes->head[Table->head[id-1].processes->cur_index - 1].status;
        
        if(is_stp){
            Table->head[id - 1].state = STOPPED;
        }else if(done_count == Table->head[id-1].processes->cur_index){ // каждая команда закончена
            Table->head[id - 1].state = DONE;
        }else{
            Table->head[id - 1].state = RUNNING;
        }
        return Table->head[id - 1].state;
    }
// возвращает id работы в которой есть процесс с заданым pid и 0 при ошибке
int FindJobWithPid(pid_t pr_pid){
    if(!Table || !Table->head)
        return 0;
    
    for(int i = 0 ; i < Table->cur_index ; ++i){
        if(!Table->head[i].processes ||!Table->head[i].processes->head){
            continue;
        }
        for(int j = 0 ; j < Table->head[i].processes->cur_index ; ++j){
            if(Table->head[i].processes->head[j].pid == pr_pid){
                return i + 1;
            }
        }
    }
    
    return 0;
    
}
//Выполнякт проверку валидности id и выдает нужную работу
Job *get_job_by_id(int id){
    if(!Table || !Table->head || id <= 0 || id - 1 >= Table->cur_index
    || Table->head[id - 1].pgid == -1){
        return NULL;
    }
    return &Table->head[id - 1];
}
//-1 при ошибке либо не существует
pid_t GetPgitWithId(int id){
    Job *job = get_job_by_id(id);
    if(!job){
        return -1;
    }
    return job->pgid;
}

const char * GetCommandWithId(int id){
    Job *job = get_job_by_id(id);
    if(!job){
        return NULL;
    }
    return job->command;
}

JobProcessArr* GetProcessesWithId(int id){
    Job *job = get_job_by_id(id);
    if(!job){
        return NULL;
    }
    return job->processes;
}

int GetStatusWithId(int id){
    Job *job = get_job_by_id(id);
    if(!job){
        return -1;
    }
    return job->status;
}

int GetStateWithId(int id){
    Job *job = get_job_by_id(id);
    if(!job){
        return -1;
    }
    return job->state;
}

int GetJobsCount(){
    if(!Table || !Table->head){
        return 0;
    }
    return Table->cur_index;
}
int SetCurJob(int id){
    if(!Table || !Table->head || id <= 0 || id > Table->cur_index){
        return 1;
    }
    if(id == current_job_id) 
        return 0;
    int tmp = current_job_id; 
    current_job_id = id;
    prev_job_id = tmp;
    return 0;
}
int SetPrevJob(int id){
    if(!Table || !Table->head || id <= 0 || id > Table->cur_index){
        return 1;
    }
    prev_job_id = id;
    return 0;
}

int FindJobBySpec(const char *spec){
    if(!Table || !Table->head){
        return 0;
    }
    if(spec == NULL
    || strcmp(spec,"%") == 0
    || strcmp(spec,"%+") == 0){
        return current_job_id;
    }else if(strcmp(spec,"%-") == 0){
        return prev_job_id;
    }else{
        if(spec[0] == '%'){
            char *check = NULL;
            strtol(spec + 1,&check,10);// приводим строку к десятичному числу
            if(check && *check != '\0'){
                return 0;
            }
            int id = atoi(spec + 1) ;
            if(!Table || !Table->head || id <=0 || id > Table->cur_index  || Table->head[id - 1].pgid == -1)
                return 0;
            return id;
        }
    }
    return 0;
}

void free_jobs_array(){
    if(!Table || !Table->head)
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
int RunningJobCount(){
    if(!Table || !Table->head){
        return 0;
    }
    int n = 0;
    for (int id = 1; id <= Table->cur_index; ++id) {
        if (GetStateWithId(id) == RUNNING) {
            n++;
        }
    }
    return n;
}
int StoppedJobCount(){
    if(!Table || !Table->head){
        return 0;
    }
    int n = 0;
    for (int id = 1; id <= Table->cur_index; ++id) {
        if (GetStateWithId(id) == STOPPED) {
            n++;
        }
    }
    return n;
}
//количество закоченных процессов работы 
int DonePrJobsCount(int id){
    Job *job = get_job_by_id(id);
    if(!job || !job->processes || !job->processes->head){
        return 0;
    }
    int n = 0;
    for(int i = 0; i < job->processes->cur_index; ++i){
        if(job->processes->head[i].state == DONE){
            n++;
        }
    }
    return n;
}

static void print_job_status_line(int id, const char *leading_nl, const char *status_col, const char *command){
    char sign = ' ';
    if(id == prev_job_id){
        sign = '-';
    }else if(id == current_job_id){
        sign = '+';
    }
    fprintf(stdout, "%s[%d]%c  %-28s%s\n",
            leading_nl, id, sign, status_col, command ? command : "");
    fflush(stdout);
}

void PrintAddJobMsg(int id){
    Job *job = get_job_by_id(id);
    if(!config.interactive || !job){
        return;
    }
    fprintf(stdout, "\n[%d] %d\n", id, job->pgid);
    fflush(stdout);
}

void PrintSTPJobMsg(int id){
    Job *job = get_job_by_id(id);
    if(!config.interactive || !job || job->state != STOPPED){
        return;
    }
    print_job_status_line(id, "\n", "Stopped", job->command);
}

void PrintDoneJobMsg(int id){
    Job *job = get_job_by_id(id);
    if(!config.interactive || !job || job->state != DONE){
        return;
    }
    print_job_status_line(id, "", "Done", job->command);
}

//рассылать живым заданиям SIGHUP и SIGCONT остановленным
void term_alarm(){
    if(!Table || !Table->head || !config.interactive || config.in_subshell){
        return ;
    }
    for(int i = 0 ; i < Table->cur_index ; ++i){
        if(!Table->head[i].processes ||!Table->head[i].processes->head){
            continue;
        }
        for(int j = 0 ; j < Table->head[i].processes->cur_index ; ++j){
            kill(Table->head[i].processes->head[j].pid , SIGHUP);
            if(Table->head[i].processes->head[j].state == STOPPED){
                kill(Table->head[i].processes->head[j].pid , SIGCONT);
            }
        }
    }
}
