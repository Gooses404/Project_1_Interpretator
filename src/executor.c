#include "executor.h"

ASTNode *root;

int executer(ASTNode *ast){
    root = ast;
    int tmp_status = 0;
    
    tmp_status = execute_node(ast, false, false);
    return tmp_status;
}
int execute_node(ASTNode *ast, bool is_bg, bool is_in_pipeline){
    int result = 0;
    pid_t pr_pid = 0;
    
    if(ast == NULL){
        return 0;
    }
    switch(ast->type){
        case NODE_COMMAND:
            return execute_command(ast, is_bg, is_in_pipeline);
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
                    setpgid(0,0);
                    result = execute_node(ast->left, false, false);
                    if (ast->right != NULL && result == 0 && config.shell_status != 3) {
                        result = execute_node(ast->right, false, false);
                    }
                    _exit(result);

                }
                setpgid(pr_pid,pr_pid);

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
                    setpgid(0,0);
                    result = execute_node(ast->left, false, false);
                    if (ast->right != NULL && result != 0 && config.shell_status != 3) {
                        result = execute_node(ast->right, false, false);
                    }
                    _exit(result);
                }
                setpgid(pr_pid,pr_pid);
                //add job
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
            result = execute_node(ast->left, true, false);
        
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
int execute_command(ASTNode *ast, bool is_bg, bool is_in_pipeline){
    int tmp_status = 0;
    pid_t pr_pid = 0;
    
    if(ast->args == NULL){
        if(ast->redir != NULL){ //создаем файл
            pr_pid = fork();
            if(pr_pid < 0 ){
                fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
                return 1;
            }else if(pr_pid == 0){
                setpgid(0,0);
                reset_child_signals();
                _exit(redirect(ast));
            }
            setpgid(pr_pid,pr_pid);
            if(!is_bg){
                tmp_status = decode_wait(pr_pid);
                return tmp_status;
            }
            int id;
            AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast), &id);
            if(config.interactive){
                fprintf(STDIN_FILENO,"[%d] %d\n",id,pr_pid);
            }
            return 0 ;
        }else{
            config.shell_status = 3;
            return 1;
        }
    }
    if(is_bg){
        // при is_bg в любом случае делаем форк и в родителе сразу выходим
        pr_pid = fork();
        if(pr_pid < 0 ){
            fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
            return 1;
        }else if(pr_pid > 0){
            setpgid(pr_pid, pr_pid);
            int id;
            AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast), &id);
            if(config.interactive){
                fprintf(STDIN_FILENO,"[%d] %d\n",id,pr_pid);
                //fflush(STDIN_FILENO);
            }
            return 0;
        }
        // отбираем терминал у фонового процесса 
        config.interactive = false;
        setpgid(0 , 0);
    }
    //Проверка на втроенную команду
    if(is_buildin(ast->args->args_arr[0])){
        int saved_stdin, saved_stdout; 
        if(!is_in_pipeline && ast->redir != NULL){
            saved_stdin = dup(STDIN_FILENO);
            saved_stdout = dup(STDOUT_FILENO);
        }
        if(redirect(ast)){
            if(!is_in_pipeline ){
                return_std(ast,saved_stdin ,saved_stdout);
            }
            if(is_bg)
                _exit(1);    
            return 1;
        }
        tmp_status = exec_buildin(ast, is_bg);
        
        if(!is_in_pipeline && return_std(ast,saved_stdin ,saved_stdout)){
            tmp_status = 1;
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
            if(redirect(ast)){
                _exit(1);
            }   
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
        setpgid(pr_pid , pr_pid);
        if(!is_bg)
            tmp_status = decode_wait(pr_pid);

        // if(!tmp_status){
        // }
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
        strcmp(cmd, "wait") == 0 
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
        if(tmp_status){
            if(is_bg)
                _exit(tmp_status);
            return tmp_status;
        }
        if(is_bg)
            _exit(tmp_status);
        free_ast(root);
        exit(tmp_status);

    } else if (strcmp(ast->args->args_arr[0], "cd") == 0) {
        return myth_cd(ast->args->args_arr);

    }else if (strcmp(ast->args->args_arr[0], "pwd") == 0){
        tmp_status = myth_pwd(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "help") == 0){
        tmp_status = myth_help(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "jobs") == 0){
        // tmp_status = myth_jobs(ast->args->args_arr);
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "kill") == 0){
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "fg") == 0){
        if(!config.interactive){
            write(STDERR_FILENO,"bash: fg: no job control\n",25);
            if(is_bg)
                _exit(1);
            return 1;
        }

        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "bg") == 0){
        if(!config.interactive){
            write(STDERR_FILENO,"bash: bg: no job control\n",25);
            if(is_bg)
                _exit(1);
            return 1;
        }   
        return tmp_status;
    }else if (strcmp(ast->args->args_arr[0], "wait") == 0){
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

    for(int i = 0 ;i < ast->redir->cur_index ; i++){

        switch(ast->redir->head[i].type){
            case TOKEN_REDIRECT_IN:
                fd = open(ast->redir->head[i].filename, O_RDONLY);
                if(fd < 0){
                    fprintf(stderr,"mysh:  %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    return 1;
                }
                if(dup2(fd ,STDIN_FILENO) < 0){
                    fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    close(fd);
                    return 1;
                }
                break;
            case TOKEN_REDIRECT_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_TRUNC ,0666);
                if(fd < 0){
                    fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    return 1;
                }
                if(dup2(fd ,STDOUT_FILENO)<0){
                    // config.shell_status = errno;
                    fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    close(fd);
                    return 1;
                }       
                break;
            case TOKEN_REDIRECT_D_OUT:
                fd = open(ast->redir->head[i].filename, O_WRONLY | O_CREAT | O_APPEND ,0666);
                if(fd < 0){
                    fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    return 1;
                }
                if(dup2(fd ,STDOUT_FILENO) < 0){
                    // config.shell_status = errno;
                    fprintf(stderr,"mysh: %s: %s\n",ast->redir->head[i].filename,strerror(errno));
                    close(fd);
                    return 1;
                }
                break;
            default:
                // config.shell_status = errno;
                fprintf(stderr,"mysh: redirection error: %s\n",strerror(errno));
                return 1;  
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

    ASTNode** stages = malloc(size * sizeof(ASTNode*));
    //собираем всех участников пайплаййна
    while(tmp_node->type == NODE_PIPELINE ){
        if(n >= size - 1){
            size *=2;
            stages = resize_node_array(stages ,size);
        }
        stages[n++] = tmp_node->right;
        tmp_node = tmp_node->left;
    }
    stages[n++] = tmp_node; //n содержит количество элементов
    pid_t pids[n];
    //Развернем массив
    for(int i = 0;i < n/2  ;i++){
        tmp_node = stages[i]; 
        stages[i] = stages[n - 1 - i];
        stages[n - 1 - i] = tmp_node; 
    }
    fflush(NULL); // чистим буферы перед форками
    // цикл запуска 
    int i;
    for(i = 0;i < n;i++){
        if (i < n - 1) { //создаем пайпы для всех кроме последнего
            if(pipe(pipe_fd) < 0){
                fprintf(stderr,"mysh: executor: pipe error %s\n",strerror(errno));  
                goto error_state;
            }
        
        }
        pids[i] = fork();


        if(pids[i] < 0 ){
            fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
            close(pipe_fd[0]);
            close(pipe_fd[1]);
            goto error_state;
        }else if(pids[i] == 0){
            setpgid(0, pids[0]);
            
            if(is_bg){
                config.interactive = false;
            }
            if(!is_bg && config.interactive){ //точно ли терминал
                tcsetpgrp(config.tty, pids[0]);
                reset_child_signals();
            }

            if(prev_fd != -1){ // проверяем на первый 

                if(dup2(prev_fd ,STDIN_FILENO) < 0){
                    // config.shell_status = errno;
                    fprintf(stderr,"mysh: dup2: %s\n", strerror(errno));
                    close(prev_fd);
                    close(pipe_fd[0]);
                    close(pipe_fd[1]);
                    _exit(1) ;
                }
                close(prev_fd);
            }
            if(i < n - 1){ // проверяем на последний  
                if(dup2(pipe_fd[1], STDOUT_FILENO) < 0){
                    // config.shell_status = errno;
                    fprintf(stderr,"mysh: dup2: %s\n", strerror(errno));
                    close(pipe_fd[0]);
                    close(pipe_fd[1]);
                    _exit(1) ;
                }
                close(pipe_fd[0]);
                close(pipe_fd[1]);
            }
            tmp_status = execute_node(stages[i],false, true);
            
            _exit(tmp_status);
        }else{ // родитель
            if (prev_fd != -1) {
                close(prev_fd);
            }
            // Сохраняем чтение из текущего канала и закрываем запись
            if (i < n - 1) {
                close(pipe_fd[1]);
                prev_fd = pipe_fd[0];
            }
            
            setpgid(pids[i], pids[0]);
            if(!is_bg && config.interactive){ //точно ли терминал
                tcsetpgrp(config.tty, pids[0]);
            }
        }
    }

    if(is_bg){
        int id = 0;
        AddJob(pids[0], pids, n, ast_to_command(ast), &id);
        if(config.interactive){
            fprintf(STDIN_FILENO,"[%d] %d\n",id,pids[0]);
        }
        free(stages);
        return 0;
    }
    for(int i = 0;i < n ;i++){
        tmp_pid = waitpid(-pids[0], &raw_status, WUNTRACED);
        if(tmp_pid == pids[n-1]) // если он являетсяя последним
            tmp_status = raw_status;
        while(tmp_pid < 0 && errno == EINTR){
            tmp_pid = waitpid(-pids[0],&raw_status,WUNTRACED);
        }        
    }

    free(stages);
    tcsetpgrp(config.tty, getpid());
    return decode_status(tmp_status);
    
    error_state:
        if(prev_fd != -1 && i < n - 1) //не первый и не последний
            close(prev_fd);
        free(stages);
        if(i == 0) // если еще ничего не создано то ничего не отлавливаем
            return 1;

        for(int j  = 0 ; j < i ; j++){ // прерываем все уже запущенные процессы
            kill(pids[j],SIGTERM );
            tmp_pid = waitpid(pids[j],&raw_status,WUNTRACED);
            while(tmp_pid < 0 && errno == EINTR){
                tmp_pid = waitpid(pids[j],&raw_status,WUNTRACED);
            }        
        }
        return 1;
    
}

int execute_subshell(ASTNode *ast, bool is_bg, bool is_in_pipeline){
    if(ast == NULL)
        return 1;
    int tmp_status = 0;
    if(is_in_pipeline){ // уже отдельный процесс
        if(redirect(ast) != 0){
            return 1;
        }
        return execute_node(ast->left, false, false);
    }
    
    pid_t pr_pid = fork();
    if(pr_pid < 0 ){
        //config.shell_status = errno;
        fprintf(stderr,"mysh: executor: fork error %s\n",strerror(errno));
        return 1;
    }else if(pr_pid == 0){
        setpgid(pr_pid, pr_pid);
        if(!is_bg && config.interactive){ //интерактивный и не фоновый
            tcsetpgrp(config.tty, pr_pid);
        }    
        if(redirect(ast) != 0){
            _exit(1);    
        }

        if(is_bg){
            config.interactive = false;
        }
        tmp_status = execute_node(ast->left, false, false);
        _exit(tmp_status);
    }
    // родитель
    setpgid(pr_pid, pr_pid);
    if(!is_bg && config.interactive){ //интерактивный и не фоновый
        tcsetpgrp(config.tty, pr_pid);
    }
    if(is_bg){
        int id = 0;
        AddJob(pr_pid, &pr_pid, 1, ast_to_command(ast), &id);
        if(config.interactive){
            fprintf(STDIN_FILENO,"[%d] %d\n",id,pr_pid);
        }
        return 0;
    }
    tmp_status = decode_wait(pr_pid);
    return tmp_status;

}
//возвращает дескрипторы и закрывает их
int return_std(ASTNode* ast,int saved_stdin , int saved_stdout){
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
            close(saved_stdin);
            return 1;
        }
        close(saved_stdin);
        close(saved_stdout);
    }
    return 0;
}
//блокирующий wait с проверкой на EINTR и расшифровка возврата
int decode_wait(pid_t pid){
    int raw_status = 0;
    int tmp = waitpid(pid,&raw_status,WUNTRACED);
    while(tmp < 0 && errno == EINTR){
        tmp = waitpid(pid,&raw_status,WUNTRACED);
    }
    if(tmp < 1)
        return 1;
    return decode_status(raw_status);
}



