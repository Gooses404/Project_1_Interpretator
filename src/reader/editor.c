#include "editor.h"
struct termios orig_termios = {0}, raw_termios = {0};
static bool is_raw = false, is_atexit = false;
void enable_raw_mode(){
    if(is_raw)
        return;
    tcgetattr(STDIN_FILENO, &orig_termios);
    raw_termios = orig_termios;
    raw_termios.c_lflag &= ~ECHO; //не пишем
    raw_termios.c_lflag &= ~ICANON; // не копим в буфере
    // raw_termios.c_lflag &= ~ISIG; // не принимаем сигналы
    // raw_termios.c_lflag &= ~IXON; // не отправляем ctrl-s\ctrl-q оригинальный так не делает      
    raw_termios.c_iflag |= ICRNL ; //наверняка заменяем \r на \n 

    raw_termios.c_oflag |= OPOST; // чтобы наверняка каретка возвращалась

    raw_termios.c_cc[VMIN] = 1; //ждем не менее 1 байта
    raw_termios.c_cc[VTIME] = 0; //наверняка убираем таймаут 
    tcsetattr(STDIN_FILENO, TCSADRAIN, &raw_termios); // не сбрасываем буфер
    is_raw = true;
}
void disable_raw_mode(){
    if(is_raw){
        tcsetattr(STDIN_FILENO, TCSADRAIN, &orig_termios);
        is_raw = false;
    }
}
//обработка стрелок
int handle_escape_ltr(int *pos, int bytes_read){
    char ltr2;
    int res = read_byte(&ltr2);
    if( res <= 0){
        return res;      
    }
    if(ltr2 =='['){
        res = read_byte(&ltr2);
        if(res <=0){
           return res;      
        }
        if(ltr2 =='D'){ //<-
            if(*pos > 0){
                (*pos)--;
                write(STDERR_FILENO, "\x1b[D", 3);
            }
        }else if(ltr2 =='C'){ //->
            if(*pos < bytes_read){
                (*pos)++;
                write(STDERR_FILENO, "\x1b[C", 3);
            }
        }else if(ltr2 >= '0' && ltr2 <= '9'){
            while( '~' < ltr2 || ltr2 < '@' ){
                res = read_byte(&ltr2); 
                if( res <= 0){
                    return res;      
                }
            }
        }   
    }

    return res;      
}
char *read_interactive_line(){
    enable_raw_mode();
    if(!is_atexit){
        atexit(disable_raw_mode); // если упадем то вернем режим терминала
        is_atexit = true;
    }
    int size_of_text_of_input = SIZE_OF_TEXT_OF_INPUT;
    char *text_of_input = malloc(size_of_text_of_input * sizeof(char));          
    char ltr = 0;
    int pos = 0, bytes_read = 0, res = 0;
    while(1){
        if(bytes_read >= size_of_text_of_input - 2){ // /\n\0
            size_of_text_of_input *= 2;
            text_of_input = Resize_char(text_of_input, size_of_text_of_input);
        }
        res =read_byte(&ltr); 
        
        if(res <= 0){
            goto read_err;
        }
        
        if(ltr == 4){ //EOF
            if (bytes_read == 0) {
                disable_raw_mode();
                free(text_of_input);
                return NULL; 
            }            
            continue; //Шелл игнорирует
        }else if(ltr == 127){ //backspase
            if(pos == 0){
                continue;
            }
            if(pos == bytes_read){
                write(STDERR_FILENO, "\b \b", 3); //стираем \b старый символ и затираем пробелом
                pos--; 
            }else{//внутри слова
                memmove(text_of_input + pos - 1, text_of_input + pos, bytes_read - pos);   
                pos--; 
                write(STDERR_FILENO, "\x1b[D", 3);
                write(STDERR_FILENO, text_of_input + pos, bytes_read - pos);
                write(STDERR_FILENO, "\x1b[K", 3);
                for(int i = 0;i < bytes_read - pos;++i)
                    write(STDERR_FILENO, "\x1b[D", 3);
                
            }

            bytes_read--;
        }else if(ltr == 27){
            res = handle_escape_ltr(&pos,bytes_read);
            if(res <= 0)
                goto read_err;
      
        }else if (ltr == '\n' || ltr == '\r'){
            write(STDERR_FILENO,"\n",1);
            text_of_input[bytes_read++] = '\n';
            goto out_of_loop;
      
        }else if(32 <= ltr && ltr <= 126){ //обычный символ
            if(pos < bytes_read){//внутри слова
                memmove(text_of_input + pos + 1, text_of_input + pos, bytes_read - pos );
                text_of_input[pos] = ltr;
                bytes_read++;
                write(STDERR_FILENO, text_of_input + pos, bytes_read - pos); 
                pos++;
                for(int i = 0;i < bytes_read - pos ;++i)
                    write(STDERR_FILENO, "\x1b[D", 3);
            }else{
                write(STDERR_FILENO,&ltr,1); //работа ECHO
                text_of_input[bytes_read++] = ltr;
                pos++;
            }
        }
    }
    read_err:
        disable_raw_mode();
        if(res < 0 && sigint_flag){
            write(STDERR_FILENO, "\n", 1);
            free(text_of_input);
            return NULL;
        }
        if(bytes_read == 0){
            free(text_of_input);
            return NULL;
        }
        goto out_of_loop;
    out_of_loop:
        text_of_input[bytes_read] = '\0';
        disable_raw_mode();
        return text_of_input ;

}
//read(STDIN_FILENO, out, 1) c перечиткой при EINTR и выходом при ctrl-с 
ssize_t read_byte(char *out){
    ssize_t res = read(STDIN_FILENO, out, 1);
    while(res < 0 && errno == EINTR && !sigint_flag)
        res = read(STDIN_FILENO, out, 1);
    return res;
}