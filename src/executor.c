#include "executor.h"

ASTNode *root;

int executer(ASTNode *ast){
    root = ast;
    int tmp_status = 0;
    
    tmp_status = execute_node(ast, false, 0);
    return tmp_status;
}
int execute_node(ASTNode *ast, bool is_bg, char is_in_pipeline){
    int result = 0;
    pid_t pr_pid = 0;
    
    if(ast == NULL){
        return 0;
    }
    switch(ast->type){
        case NODE_COMMAND:
            return execute_command(ast, is_bg, is_in_pipeline);
        case NODE_ERR_PIPELINE:
            return execute_pipeline(ast, is_bg);
        case NODE_PIPELINE:
            return execute_pipeline(ast, is_bg);
        case NODE_AND:
            //Если is_bg то создаем дочерний и делаем все в нем
            if(is_bg){
                pr_pid = fork();
                if(pr_pid < 0){
                    fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
                    return 1;
                }else if(pr_pid == 0){
                    child_defaut_set(pr_pid,pr_pid,true);
                    result = execute_node(ast->left, false, 0);
                    if (ast->right != NULL && result == 0 && config.shell_status != 3) {
                        result = execute_node(ast->right, false, 0);
                    }
                    _exit(result);

                }
                if(!config.in_subshell && config.interactive){
                    setpgid(pr_pid,pr_pid);
                }
                int id = AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast));
                PrintAddJobMsg(id);
                return 0 ;
            }else{
                result = execute_node(ast->left, false, is_in_pipeline);
                if (ast->right != NULL && result == 0 && config.shell_status != 3) {
                    result = execute_node(ast->right, false, is_in_pipeline);
                }
                return result;
            }
        case NODE_OR:
            //Если is_bg то создаем дочерний и делаем все в нем
            if(is_bg){
                pr_pid = fork();
                if(pr_pid < 0){
                    fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
                    return 1;
                }else if(pr_pid == 0){
                    child_defaut_set(pr_pid,pr_pid,true);
                    result = execute_node(ast->left, false, 0);
                    if (ast->right != NULL && result != 0 && config.shell_status != 3) {
                        result = execute_node(ast->right, false, 0);
                    }
                    _exit(result);
                }
                if(!config.in_subshell && config.interactive){
                    setpgid(pr_pid,pr_pid);
                }
                int id = AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast));
                PrintAddJobMsg(id);
                return 0 ;
            }else{
                result = execute_node(ast->left, false, is_in_pipeline);
                if (ast->right != NULL && result != 0 && config.shell_status != 3) {
                    result = execute_node(ast->right, false, is_in_pipeline);
                }
                return result;
            }
        case NODE_SEQ:
            result = execute_node(ast->left, false, is_in_pipeline);
            if (ast->right != NULL) {
                result = execute_node(ast->right, is_bg, is_in_pipeline);
            }
            return result;

        case NODE_BG:
            result = execute_node(ast->left, true, 0);
        
            if(ast->right)
                result = execute_node(ast->right, is_bg, is_in_pipeline); // спускаем is_bg ниже для правой ветви а левую в фоне

            return result;
        case NODE_SUBSHELL:
            return execute_subshell(ast, is_bg, is_in_pipeline);
        default:
            fprintf(stderr, "mysh: executor: Unknown AST node type: %d\n", ast->type);
    }
    return result;
}
int execute_command(ASTNode *ast, bool is_bg, char is_in_pipeline){
    int tmp_status = 0;
    pid_t pr_pid = 0;
    
    if(ast->args == NULL){ //Функционал пустого редиракта вырезан из за нового тз
        // if(ast->redir != NULL){ //создаем файл
        //     pr_pid = fork();
        //     if(pr_pid < 0 ){
        //         fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
        //         return 1;
        //     }else if(pr_pid == 0){
        //         child_defaut_set(pr_pid,pr_pid,false); //false чтобы точно не забрал терминал
        //         _exit(redirect(ast));
        //     }
        //     if(!config.in_subshell)
        //         setpgid(pr_pid,pr_pid);
        //     if(!is_bg){
        //         tmp_status = decode_wait(pr_pid);
        //         AddSTPJob(pr_pid, &pr_pid, 1, ast);
        //         return tmp_status;
        //     }
        //     AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast));
        //     return 0 ;
        // }else{
            config.shell_status = 3;
            return 1;
        //}
    }
    if(is_bg){
        // при is_bg в любом случае делаем форк и в родителе сразу выходим
        pr_pid = fork();
        if(pr_pid < 0 ){
            fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
            return 1;
        }else if(pr_pid > 0){
            if(!config.in_subshell && config.interactive)
                setpgid(pr_pid, pr_pid);
            int id = AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast));
            PrintAddJobMsg(id);
            
            return 0;
        }
        // отбираем терминал у фонового процесса 
        child_defaut_set(pr_pid,pr_pid,true); // если фоновый то передача терминала нигде не сломается
    }
    //Проверка на втроенную команду
    if(is_buildin(ast->args->args_arr[0])){
        int saved_stdin = -1, saved_stdout = -1, saved_stderr = -1; 
        if(!is_in_pipeline && ast->redir != NULL){
            saved_stdin = dup(STDIN_FILENO);
            saved_stdout = dup(STDOUT_FILENO);
            saved_stderr = dup(STDERR_FILENO);
        }
        if(redirect(ast)){
            if(!is_in_pipeline){
                return_std(ast,saved_stdin ,saved_stdout,saved_stderr);
            }
            if(is_bg)
                _exit(1);    
            return 1;
        }
        if(is_in_pipeline == 2) //ERR PIPE и redir перенаправил STDOUT_FILENO но не STDERR_FILENO
            dup2(STDOUT_FILENO, STDERR_FILENO);
        tmp_status = exec_buildin(ast, is_bg);
        //проверяем в условии чтобы не перезаписать tmp_status 
        if(!is_in_pipeline){
            if(config.shell_status == -5){
                if(saved_stdin >= 0)
                    close(saved_stdin);
                if(saved_stdout >= 0)
                    close(saved_stdout);
                if(saved_stderr >= 0)
                    close(saved_stderr);
                config.shell_status = 0;
            }else if(return_std(ast,saved_stdin ,saved_stdout, saved_stderr)){
                tmp_status = 1;
            }
        }
        //для exit специальное значение config.shell_status = -1
        if(config.shell_status == -1){
            term_alarm();
            free_ast(root);
            free_jobs_array();
            if(is_bg || is_in_pipeline){//следовательно в дочернем
                _exit(tmp_status);
            }else{
                exit(tmp_status);
            }
        }
        if(is_bg)
            _exit(tmp_status);
        return tmp_status;

    }else{
        if(!is_bg && !is_in_pipeline){ // Если в пайпе или bg то еще один форк не нужен
            pr_pid = fork();
        }
        if(pr_pid < 0 ){
            fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
            return 1;
        }else if(pr_pid == 0){
            if(!is_bg && !is_in_pipeline) //если фоновый или часть пайплайна то это все уже выполнено
                child_defaut_set(pr_pid,pr_pid,is_bg);            

            if(redirect(ast)){
                _exit(1);
            }
            if(is_in_pipeline == 2) //ERR PIPE и redir перенаправил STDOUT_FILENO но не STDERR_FILENO
                dup2(STDOUT_FILENO, STDERR_FILENO);
           
            if(execvp(ast->args->args_arr[0], ast->args->args_arr) != 0){
                int err = errno;
                fprintf(stderr,"mysh: executor: %s %s\n",ast->args->args_arr[0],strerror(errno));
                if(err == ENOENT){
                    _exit(127);
                }else{
                    _exit(126);
                }
           }
        }
        //не проверяем is_bg так как с ним родитель бы уже вышел
        if(!config.in_subshell && config.interactive){
                setpgid(pr_pid , pr_pid);
                tcsetpgrp(config.tty, pr_pid);//отдаем терминал
        }
        tmp_status = decode_wait(pr_pid);
        int id = AddSTPJob(pr_pid, &pr_pid, 1, ast);
        PrintSTPJobMsg(id);
        
        if(config.interactive && !config.in_subshell)
            tcsetpgrp(config.tty, getpgrp());//возвращаем терминал

    }
    return tmp_status;
}

bool is_buildin(const char *cmd){
    if (strcmp(cmd, "echo") == 0 ||
        strcmp(cmd, "exit") == 0 ||
        strcmp(cmd, "cd") == 0   ||
        strcmp(cmd, "pwd") == 0  ||
        strcmp(cmd, "help") == 0 ||
        strcmp(cmd, "jobs") == 0 ||
        strcmp(cmd, "fg") == 0   ||
        strcmp(cmd, "bg") == 0   ||
        strcmp(cmd, "kill") == 0 ||
        strcmp(cmd, "wait") == 0 ||
        strcmp(cmd, "exec") == 0 ||
        strcmp(cmd, "umask") == 0 ||
        strcmp(cmd, "disown") == 0
        ) {
        return true;
    }else{
        return false;

    }
    
}
int exec_buildin(ASTNode *ast, bool is_bg){
    int tmp_status = 0;
    if (strcmp(ast->args->args_arr[0], "echo") == 0) {
        
        return myth_echo(ast->args->args_arr);
    } else if (strcmp(ast->args->args_arr[0], "exit") == 0) {
        
        tmp_status = myth_exit(ast->args->args_arr);
        if(tmp_status >= 0){
            config.shell_status = -1;
            
        }else{
            tmp_status = -tmp_status; 
        }
        return tmp_status;

    } else if (strcmp(ast->args->args_arr[0], "cd") == 0) {
        return myth_cd(ast->args->args_arr);

    }else if (strcmp(ast->args->args_arr[0], "pwd") == 0){
        tmp_status = myth_pwd(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "help") == 0){
        tmp_status = myth_help(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "jobs") == 0){
        tmp_status = myth_jobs(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "kill") == 0){
        tmp_status = myth_kill(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "fg") == 0){
        if(!config.interactive || config.in_subshell){
            write(STDERR_FILENO,"mysh: fg: no job control\n",25);
            if(is_bg)
                _exit(1);
            return 1;
        }
        tmp_status = myth_fg(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "bg") == 0){
        if(!config.interactive || config.in_subshell){
            write(STDERR_FILENO,"mysh: bg: no job control\n",25);
            if(is_bg)
                _exit(1);
            return 1;
        }   
        tmp_status = myth_bg(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "wait") == 0){
        tmp_status = myth_wait(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "exec") == 0){
        tmp_status = myth_exec(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "umask") == 0){
        tmp_status = myth_umask(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "disown") == 0){
        tmp_status = myth_disown(ast->args->args_arr);
        return tmp_status;
    }
    return 1;
}

int redirect(ASTNode *ast){
    if(ast == NULL)
        return 1;
    if(ast->redir == NULL)
        return 0;
    int fd;
    int tmp = 0;
    for(int i = 0 ;i < ast->redir->cur_index ; i++){

        switch(ast->redir->head[i].type){
            case TOKEN_REDIRECT_IN:
                fd = open(ast->redir->head[i].filename, O_RDONLY);
                break;
            case TOKEN_REDIRECT_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_TRUNC ,0666);       
                break;
            case TOKEN_REDIRECT_D_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_APPEND ,0666);
                break;
            case TOKEN_REDIRECT_IN_OUT:
                fd = open(ast->redir->head[i].filename, O_RDWR | O_CREAT,0666);
                break;
            case TOKEN_REDIRECT_ERR_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_TRUNC ,0666);       
                break;
            case TOKEN_REDIRECT_ERR_D_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_APPEND ,0666);       
                break;
            
            default:
                fprintf(stderr,"mysh: redirection error: %s\n",strerror(errno));
                return 1;  
        }
        if(fd < 0){
            fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
            return 1;
        }
        if(ast->redir->head[i].type == TOKEN_REDIRECT_IN || ast->redir->head[i].type == TOKEN_REDIRECT_IN_OUT){// STDIN
            tmp = dup2(fd ,STDIN_FILENO);
        }else { // STDOUT
            tmp = dup2(fd ,STDOUT_FILENO); 
        }
        if(tmp < 0){
            // config.shell_status = errno;
            fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
            close(fd);
            return 1;
        }
        if( ast->redir->head[i].type == TOKEN_REDIRECT_ERR_D_OUT || 
            ast->redir->head[i].type == TOKEN_REDIRECT_ERR_OUT){
            tmp = dup2(fd ,STDERR_FILENO); 
            if(tmp < 0){
                // config.shell_status = errno;
                fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                close(fd);
            return 1;
        }
        }

        close(fd);
    }   
    return 0;

}
int execute_pipeline(ASTNode *ast, bool is_bg){
    if(ast == NULL)
        return 1;
    int tmp_status = 0, raw_status = 0 ,tmp_pid = 0;
    int n = 0, size = SIZE_OF_PIPES;
    ASTNode* tmp_node = ast;
    int prev_fd = -1;
    int pipe_fd[2];
    char *err_pipes = malloc(size * sizeof(char)); //char поскольку уже есть функция для расширения и bool больше  
    ASTNode** stages = malloc(size * sizeof(ASTNode*));
    //собираем всех участников пайплайна
    while(tmp_node->type == NODE_PIPELINE ||
          tmp_node->type == NODE_ERR_PIPELINE){
        if(n >= size - 1){
            size *= 2;
            stages = Resize_node_array(stages ,size);
            err_pipes = Resize_char(err_pipes ,size);
        }
        if(tmp_node->type == NODE_ERR_PIPELINE){
            err_pipes[n] = 1;
        }else{
            err_pipes[n] = 0;
        }
        stages[n++] = tmp_node->right;
        tmp_node = tmp_node->left;
    }
    stages[n++] = tmp_node; //n содержит количество элементов
    pid_t pids[n];
    pid_t pgid;

    char tmp_err_pipe;
    //Развернем массивы
    for(int i = 0;i < n/2  ;i++){
        tmp_node = stages[i]; 
        stages[i] = stages[n - 1 - i];
        stages[n - 1 - i] = tmp_node; 
    }
    for(int i = 0;i < (n - 1)/2  ;i++){
        tmp_err_pipe = err_pipes[i]; 
        err_pipes[i] = err_pipes[n - 2 - i];
        err_pipes[n - 2 - i] = tmp_err_pipe;         
    }

        fflush(NULL); // чистим буферы перед форками
        // цикл запуска 
    int i;
    for(i = 0;i < n;i++){
        if (i < n - 1) { //создаем пайпы для всех кроме последнего
            if(pipe(pipe_fd) < 0){
                fprintf(stderr,"mysh: executor: pipe error %s\n",strerror(errno));  
                goto abort_all;
            }
        }
        pids[i] = fork();
        pgid = pids[0];

        if(pids[i] < 0 ){
            fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
            close(pipe_fd[0]);
            close(pipe_fd[1]);
            goto abort_all;
        }else if(pids[i] == 0){
            child_defaut_set(0,pgid,is_bg);
            
            if(prev_fd != -1){ // проверяем на первый 
                if(dup2(prev_fd ,STDIN_FILENO) < 0){
                    close(prev_fd);
                    goto dup2_error;
                }
                close(prev_fd);
            }
            if(i < n - 1){ // проверяем на последний  
                if(dup2(pipe_fd[1], STDOUT_FILENO) < 0){
                    goto dup2_error;
                }
                close(pipe_fd[0]);
                close(pipe_fd[1]);
            }
            //определяем тип пайпа
            char is_in_pipeline = 1;
            if(i < n - 1 && err_pipes[i])
                is_in_pipeline = 2;
            tmp_status = execute_node(stages[i], false, is_in_pipeline);
            
            _exit(tmp_status);
        }else{ /////////////////// родитель
            if (prev_fd != -1) {
                close(prev_fd);
            }
            // Сохраняем чтение из текущего канала и закрываем запись
            if (i < n - 1) {
                close(pipe_fd[1]);
                prev_fd = pipe_fd[0];
            }
            if(!config.in_subshell && config.interactive){ // если мы уже в подоболочке то отделяться не нужно
                setpgid(pids[i], pgid);
                if(!is_bg ){ //точно ли терминал
                    tcsetpgrp(config.tty, pgid);
                }
            }
        }
    }
    
    free(err_pipes);
    if(is_bg){
        int id = AddJob(pgid, pids, n, ast_to_command(ast));
        PrintAddJobMsg(id);
        free(stages);
        return 0;
    }
    for(int i = 0;i < n ;i++){ //ждем n процессов из группы пайпа если это один остановится то весь процесс остановлен
        if(config.in_subshell || !config.interactive){ // чтобы не перехватить чужой процесс так как в одной группе
            tmp_pid = waitpid(pids[i], &raw_status, WUNTRACED);
            while(tmp_pid < 0 && errno == EINTR){
               tmp_pid = waitpid(pids[i],&raw_status,WUNTRACED);
            }
        }else{
            tmp_pid = waitpid(-pgid, &raw_status, WUNTRACED);
            while(tmp_pid < 0 && errno == EINTR){
                tmp_pid = waitpid(-pgid,&raw_status,WUNTRACED);    
            }            
        }
        if(tmp_pid == pids[n-1]) // если он является последним
            tmp_status = raw_status;
        if(WIFSTOPPED(raw_status)){
            config.shell_status = -2;
            break;
        }        
    }
    
    int id = AddSTPJob(pgid, pids, n, ast);
    PrintSTPJobMsg(id);
    free(stages);
    if(config.interactive && !config.in_subshell){ //точно ли вовращаем
        tcsetpgrp(config.tty, getpgrp());
    }
    return decode_status(tmp_status);
    dup2_error:
        fprintf(stderr,"mysh: dup2: %s\n", strerror(errno));
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        _exit(1) ;
    abort_all:
        if(prev_fd != -1 && i < n - 1) //не первый и не последний
            close(prev_fd);
        free(err_pipes);
        free(stages);
        if(i == 0) // если еще ничего не создано то ничего не отлавливаем
            return 1;

        for(int j  = 0 ; j < i ; j++){ // прерываем все уже запущенные процессы
            kill(pids[j],SIGTERM);
            tmp_pid = waitpid(pids[j],&raw_status,WUNTRACED);
            while(tmp_pid < 0 && errno == EINTR){
                tmp_pid = waitpid(pids[j],&raw_status,WUNTRACED);
            }        
        }
        return 1;
    
}

int execute_subshell(ASTNode *ast, bool is_bg, char is_in_pipeline){
    if(ast == NULL)
        return 1;
    int tmp_status = 0;
    if(is_in_pipeline){ // уже отдельный процесс
        if(redirect(ast) != 0){
            return 1;
        }
        if(is_in_pipeline == 2) //ERR PIPE и redir перенаправил STDOUT_FILENO но не STDERR_FILENO
            dup2(STDOUT_FILENO, STDERR_FILENO);
        return execute_node(ast->left, false, 0);
    }
    
    pid_t pr_pid = fork();
    if(pr_pid < 0 ){
        fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
        return 1;
    }else if(pr_pid == 0){
        if(redirect(ast) != 0){
            _exit(1);    
        }
        if(is_in_pipeline == 2) //ERR PIPE и redir перенаправил STDOUT_FILENO но не STDERR_FILENO
            dup2(STDOUT_FILENO, STDERR_FILENO);
        child_defaut_set(pr_pid, pr_pid, is_bg);
        
        tmp_status = execute_node(ast->left, false, 0);//is_bg = false чтоб не делать форк
        _exit(tmp_status);
    }
    // родитель
    if(!config.in_subshell && config.interactive){
        setpgid(pr_pid, pr_pid);
        if(!is_bg ){ //интерактивный и не фоновый
            tcsetpgrp(config.tty, pr_pid);
        }
    }
    if(is_bg){
        int id = AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast));
        PrintAddJobMsg(id);
        return 0;
    } 
    tmp_status = decode_wait(pr_pid);
    int id = AddSTPJob(pr_pid, &pr_pid, 1, ast);
    PrintSTPJobMsg(id);

    if(config.interactive && !config.in_subshell){ //интерактивный и не фоновый
        tcsetpgrp(config.tty, getpgrp()); //возвращаем терминал
    }    


    return tmp_status;

}
//возвращает дескрипторы и закрывает их
int return_std(ASTNode* ast,int saved_stdin , int saved_stdout, int saved_stderr){
    int result;
    if(ast->redir){
        result = dup2(saved_stdin, STDIN_FILENO);
        while(errno == EINTR && result < 0){
            result = dup2(saved_stdin, STDIN_FILENO);
        }
        if(result < 0){    
            config.shell_status = 3;
            fprintf(stderr,"mysh: dup2: %s\n",strerror(errno));
            close(saved_stdin);
            close(saved_stderr);
            close(saved_stdout);

            return 1;
        }
        result = dup2(saved_stdout, STDOUT_FILENO);
        while(errno == EINTR && result < 0){
            result = dup2(saved_stdout, STDOUT_FILENO);
        }
        if(result < 0){
            config.shell_status = 3;
            fprintf(stderr,"mysh: dup2: %s\n",strerror(errno));
            close(saved_stdout);
            close(saved_stderr);
            close(saved_stdin);
            return 1;
        }
        result = dup2(saved_stderr, STDERR_FILENO);
        while(errno == EINTR && result < 0){
            result = dup2(saved_stderr, STDERR_FILENO);
        }
        if(result < 0){
            config.shell_status = 3;
            fprintf(stderr,"mysh: dup2: %s\n",strerror(errno));
            close(saved_stdout);
            close(saved_stderr);
            close(saved_stdin);
            return 1;
        }
        close(saved_stderr);
        close(saved_stdin);
        close(saved_stdout);
    }
    return 0;
}
/*блокирующий wait с проверкой на EINTR и расшифровка возврата
    return -1 - ошибка waitpid
*/
int decode_wait(pid_t pid){
    int raw_status = 0;
    int tmp = waitpid(pid,&raw_status,WUNTRACED);
    while(tmp < 0 && errno == EINTR){
        tmp = waitpid(pid,&raw_status,WUNTRACED);
    }
    if(WIFSTOPPED(raw_status)){
        config.shell_status = -2;
    }
    if(tmp < 1)
        return -1;
    return decode_status(raw_status);
}
/*Стандартное для дочернего процесса:
 задание группы если не внук,передача терминала если нужно и возвращение сигналов*/
void child_defaut_set(pid_t pr_pid,pid_t pr_pgid,bool is_bg){
    if(!config.in_subshell && config.interactive){ //если не интерактивный то работы в фоне нет
        setpgid(pr_pid, pr_pgid);
        if(!is_bg){ //интерактивный и не фоновый
            tcsetpgrp(config.tty, getpgrp());
        }   
    }
    if(is_bg){
        config.interactive = false;
    } 
    config.in_subshell = true;
    reset_child_signals();
    
}



