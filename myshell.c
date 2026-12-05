#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "parser.h"
#include <errno.h>

#define SIZE 1024

void mandatoExt(tcommand *mandato);

int main(void){
    char buffer [SIZE];
    tline *linea;

    printf("msh> ");
    fflush(stdout);
    while(fgets(buffer,SIZE,stdin) != NULL){
        linea = tokenize(buffer);
        if(linea!=NULL && linea -> ncommands > 0){
            if(strcmp(linea -> commands[0].argv[0], "exit") == 0){
                break; // ns si esto sera correcto pero es lo primero q se me ha ocurrido
            }
            else{
                mandatoExt(&linea->commands[0]);
            }
        }    
        printf("msh> ");
        fflush(stdout);
    }

    return 0;
}

void mandatoExt(tcommand *mandato){
    pid_t pid;

    if(mandato -> filename == NULL){
        fprintf(stderr, "No existe ese mandato");
        return;
    }
    pid = fork();
    if(pid < 0){
        fprintf(stderr, "Error en el fork: %s",strerror(errno));
    }
    else if(pid == 0){
        execv(mandato->filename, mandato->argv);
        fprintf(stderr, "Error en el exec: %s\n", strerror(errno));
        exit(1);
    }
    else{
        waitpid(pid, NULL, 0);
        printf("El hijo termino");
        return;
    }
}
