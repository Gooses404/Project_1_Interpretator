
#include "commands.h"
#include "lexer.h"
#include "parser.h"
#include "editor.h"
char* Resize_char(char* input, int size){
    char* new_input = (char*)realloc(input, size * sizeof(char));
    if (new_input == NULL) {    
        free(input);
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    return new_input;
}
char* read_input(int fd){
    if(config.interactive){ //Только из STDIN
        return read_interactive_line();
    }else{
        return read_input_line(fd);
    }
}

char buf[SIZE_OF_BUF];
int buf_pos = 0;
ssize_t res = 0;
char* read_input_line(int fd){
    int bytes_read = 0 ; 
    int size_of_text_of_input = SIZE_OF_TEXT_OF_INPUT;
    char *text_of_input = malloc(size_of_text_of_input * sizeof(char));          
    if(text_of_input == NULL){
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    
        while(1){    // по одному
        // читаем новое только если предыдущий buf уже полностью обработан
        if(buf_pos >= res){ 
            buf_pos = 0;
            res = read(fd, buf, SIZE_OF_BUF);
        }
        
        if(res == -1 ){
            if (errno == EINTR ){
                if(sigint_flag){ //если через ctrl-c то чистим всю комманду и выходим 
                    free(text_of_input);
                    //sigint_flag = 0 ;
                    write(STDERR_FILENO,"\n",1);
                    return NULL;
                }
                continue; // Прерывание сигналом 
            }
            free(text_of_input);
            return NULL;

        }
        if( res == 0 ){ // EOF
            if (bytes_read == 0) {
                free(text_of_input);
               // free(buf);
                return NULL; 
            }
            
            break;
        }
        // buf pos всегда на следующем к концу цикла
        while(buf_pos < res){
            // проверка размера
            if(bytes_read >= size_of_text_of_input - 2){ // /\n\0
                size_of_text_of_input *= 2;
                text_of_input = Resize_char(text_of_input, size_of_text_of_input);
            }
            text_of_input[bytes_read++] = buf[buf_pos];
            if(buf[buf_pos++] == '\n' ){  // выход 
                goto out_of_loop;
            }
        
        }
        
    }
    out_of_loop:
    //free(buf);
    text_of_input[bytes_read] = '\0';
    return text_of_input ;

}


char* merge_input_strings(char* s1, char* s2) {
    if (!s1 || !s2) {
        free(s2);
        return NULL;
    }
    size_t n1 = strlen(s1);
    size_t n2 = strlen(s2);
    char* s3 = (char*)realloc(s1, n1 + n2 + 1);
    if (!s3) {
        free(s2);
        return NULL;
    }
    memcpy(s3 + n1, s2, n2 + 1); // сохраняем \n в конце s1
    free(s2);
    return s3;
}
void reader_test_mode() {
    char *text_of_input = read_input(0);
    if (text_of_input == NULL) {
        exit(0); // Безопасный выход при EOF / Ctrl+D
    }
    printf("text_of_input: '%s'\nlen: %zu\n", text_of_input, strlen(text_of_input));
    free(text_of_input);
}

// расшифровка возврата
int decode_status(int raw_status){
    if (WIFEXITED(raw_status)) {
        return WEXITSTATUS(raw_status);
    } else if (WIFSIGNALED(raw_status)) {
        return 128 + WTERMSIG(raw_status);
    } else if (WIFSTOPPED(raw_status)) {
        return 128 + WSTOPSIG(raw_status);
    }
    return 1;
}

TokenArray* tokenize_cycle(char **text_of_input_ptr){
    
    TokenArray* head = tokenize(text_of_input_ptr);
    while(config.shell_status == -3){
        if (config.interactive)
             write(STDERR_FILENO, "> ", 2);
        char* tmp_text = read_input(0);
        if(!tmp_text){ //EOF или sigint
            if(sigint_flag){ //если через ctrl-c то выхoд
                //sigint_flag = 0;
                return NULL;
            }
            config.shell_status = 2;
            write(STDERR_FILENO,"mysh: lexer: unexpected EOF\n",strlen("mysh: lexer: unexpected EOF\n"));
            return NULL;        
        }
        
        *text_of_input_ptr = merge_input_strings(*text_of_input_ptr , tmp_text);
        if (*text_of_input_ptr == NULL) {
            errno = 2;
            config.shell_status = 2;
            if(config.interactive){
                write(STDERR_FILENO,"mysh: lexer: allocation error\n",strlen("mysh: lexer: allocation error\n"));
            }
            return NULL;
        }
        head = tokenize(text_of_input_ptr);
    }
    return head;
}

ASTNode* parse_cycle(TokenArray **head_ptr){
    ASTNode *root = parse_tokens(*head_ptr);
    TokenArray *new_head;
    while(config.shell_status == -4){
        if (config.interactive)
             write(STDERR_FILENO, "> ", 2);
        char *tmp_text = read_input(0);
        if(!tmp_text){ //EOF или sigint
            if(sigint_flag){ //если через ctrl-c то выхoд
                //sigint_flag = 0;
                return NULL;
            }
            config.shell_status = 2;
            write(STDERR_FILENO,"mysh: lexer: unexpected EOF\n",strlen("mysh: lexer: unexpected EOF\n"));
            return NULL;        
        }

        new_head = tokenize_cycle(&tmp_text);
        free(tmp_text);
        if (new_head == NULL) {
            if(config.shell_status == 0){
                config.shell_status = -4;
                continue;
            }
            if(sigint_flag){ //если через ctrl-c то выхoд
                return NULL;
            }
            return NULL;
        }
        *head_ptr = merge_token_arrs(*head_ptr,new_head);
        root = parse_tokens(*head_ptr);
    }
    return root;

}