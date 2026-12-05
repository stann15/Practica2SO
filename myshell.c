#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include "parser.h"

#define SIZE 1024

void mandatoExt(tline *linea);
void mandatoCd(tline *linea);
void mandatoUmask(tline *linea);

int main(void){
    char buffer [SIZE];
    tline *linea;

    printf("msh> ");
    fflush(stdout);
    while(fgets(buffer,SIZE,stdin) != NULL){
        linea = tokenize(buffer);
        if(linea != NULL && linea -> ncommands > 0){
            if(strcmp(linea -> commands[0].argv[0], "exit") == 0){
                break; // si el usuario ejecuta exit salimos del programa de manera ordenada
            }
            else if(strcmp(linea -> commands[0].argv[0], "cd") == 0){
                mandatoCd(linea);
            }
            else if(strcmp(linea -> commands[0].argv[0], "umask") == 0){
                mandatoUmask(linea);
            }
            else{//en caso de que no sea un mandato interno
                mandatoExt(linea);
            }
        }
        printf("msh> ");
        fflush(stdout);
    }

    return 0;
}

void mandatoExt(tline *linea){
    pid_t pid;
    int fd;

    if(linea -> commands[0].filename == NULL){ // el mandato no existe
        fprintf(stderr,"%s: No se encuentra el mandato\n",linea -> commands[0].argv[0]);
        return;
    }
    pid = fork();
    if(pid < 0){ // ha habido un error al crear el hijo
        fprintf(stderr,"Error en el fork: %s\n",strerror(errno));
    }
    else if(pid == 0){ 
        if(linea -> redirect_input != NULL){ // hay un fichero al que dirige la entrada
            fd = open(linea -> redirect_input, O_RDONLY);
            if(fd == -1){ // ha habido un error abriendo el fichero
                fprintf(stderr,"%s: Error. %s\n",linea -> redirect_input, strerror(errno));
                exit(1);
            }
            dup2(fd, 0); //redirigimos la lectura
            close(fd);
        }
        if(linea -> redirect_output != NULL){ // hay un fichero al que dirige la salida
            fd = open(linea -> redirect_output, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if(fd == -1){
                fprintf(stderr,"%s: Error. %s\n",linea -> redirect_output, strerror(errno));
                exit(1);
            }
            dup2(fd, 1); //redirigimos la salida
            close(fd);
        }
        if(linea -> redirect_error != NULL){ // hay un fichero al que dirige el error
            fd = open(linea -> redirect_error, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if(fd == -1){
                fprintf(stderr,"%s: Error. %s\n",linea -> redirect_error, strerror(errno));
                exit(1);
            }
            dup2(fd, 2); //redirigimos el error
            close(fd);
        }
        execv(linea -> commands[0].filename, linea -> commands[0].argv);
        fprintf(stderr,"Error: %s\n",strerror(errno));
        exit(1);
    }
    else{
        waitpid(pid, NULL, 0);
    }
}