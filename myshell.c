#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include "parser.h"
#include <sys/stat.h>
#include <signal.h>//include para el ctrl C

#define SIZE 1024
#define MAXTRABAJOS 32
#define ACTIVO 1
#define PARADO 0

typedef struct{
    int id;
    pid_t *pids; //array con los PIDS de los procesos
    int numPids; //nº de procesos que tiene el trabajo
    int vivos;
    char *texto; //linea que escribe el usuario
    int estado;
} tTrabajo;
tTrabajo trabajos[MAXTRABAJOS];
int contadorTrabajos = 0;
int siguienteId = 1; //numero que se le dará al siguiente trabajo
int flagFg = 0;//como se usa en varios sitios tiene que ser global  

void directorSenal(int sig);
void mandatoExt(tline *linea, char *texto);
void mandatoCd(tline *linea);
void mandatoUmask(tline *linea);
void mandatoJobs(tline *linea);
void mandatoBg(tline *linea);
void anadirTrabajo(pid_t *pids, int numPids, char *texto, int estado);
void revisarTrabajos();

int main(void){
    char buffer [SIZE]; //utilizado para guardar la linea
    tline *linea; //linea analizada por tokenize
    size_t len;
    int i;

    signal(SIGINT,directorSenal);
    signal(SIGTSTP,directorSenal);
    printf("msh> ");
    fflush(stdout);
    while(fgets(buffer,SIZE,stdin) != NULL){
        len = strlen(buffer);//cuenta los carácteres de la línea que hemos recibido por medio de fgets 
        if (len > 0 && buffer[len - 1] == '\n'){
            buffer[len - 1]='\0'; //quitamos el salto de linea por si luego hay que mostrarlo
        }
        linea = tokenize(buffer);
        if(linea != NULL && linea -> ncommands > 0){//si es exit,cd,umask entra en el si no es un mandato externo
            if(strcmp(linea -> commands[0].argv[0], "exit") == 0){
                break; // si el usuario ejecuta exit salimos del programa de manera ordenada
            }
            else if(strcmp(linea -> commands[0].argv[0], "cd") == 0){
                mandatoCd(linea);
            }
            else if(strcmp(linea -> commands[0].argv[0], "umask") == 0){
                mandatoUmask(linea);
            }
            else if(strcmp(linea -> commands[0].argv[0], "jobs") == 0){
                mandatoJobs(linea);
            }
            else if(strcmp(linea -> commands[0].argv[0], "bg") == 0){
                mandatoBg(linea);
            }
            else{//en caso de que no sea un mandato interno
                mandatoExt(linea,buffer);
            }
        }
        revisarTrabajos();
        printf("msh> ");
        fflush(stdout);
    }
    for(i = 0; i < contadorTrabajos; i++){ //liberamos memoria antes de salir
        free(trabajos[i].pids);
        free(trabajos[i].texto);
    }   
    return 0;
}

void mandatoExt(tline *linea, char *texto){
    pid_t pid; // nos indica si el hijo se ha creado bien
    int fd; // nos indica si el fichero se ha abierto bien
    pid_t *pids; // array dinamico con los Pids de los hijos
    int tubo[2];//extremo de lectura y extremo escritura
    int anterior;
    int i;// lo usamos para recorrer
    int estado;
    int parado; // 1 si se hace ctrl+z
    int numProcesos; //numero de hijos creados

    for(i = 0; i < linea -> ncommands; i++){//vamos recorriendo todos los mandatos para ver si existen
        if(linea -> commands[i].filename == NULL){ // el mandato no existe
            fprintf(stderr,"%s: No se encuentra el mandato\n",linea -> commands[i].argv[0]);
            return;
        }
    }
    pids = (pid_t *) malloc(linea -> ncommands * sizeof(pid_t));//reservamos el hueco para guardar los pids de los hijos
    if(pids == NULL){
        fprintf(stderr,"Error de memoria\n");//si ha habido un error de al reservar memoria
        exit(1);//error irrecuperable
    }
    if(linea -> background == 0){ //se ejecuta en primer plano
           flagFg = 1;
    }
    anterior = -1; // el primer mandato no tiene tuberia anterior
    for(i = 0; i < linea -> ncommands; i++){
        if(i < linea -> ncommands - 1){ //si no es el ultimo creamos la tuberia hacia el siguiente
            if(pipe(tubo) == -1){
                fprintf(stderr,"Ha ocurrido un error en el pipe\n");
                exit(1);//error irrecuperable
            }
        }
        pid = fork();
        if(pid < 0){ // ha habido un error al crear el hijo
            fprintf(stderr,"Error en el fork: %s\n",strerror(errno));
            exit(1);//error irrecuperable
        }
        else if(pid == 0){
            if(linea -> background){ 
                signal(SIGINT,SIG_IGN);//ignoramos ctrl+c
                signal(SIGTSTP,SIG_IGN);// ignoramos ctrl+z
            }
            else{
                signal(SIGINT,SIG_DFL);
                signal(SIGTSTP,SIG_DFL);
            }
            if(i == 0 && linea -> redirect_input != NULL){ // hay un fichero al que dirige la entrada 
                fd = open(linea -> redirect_input, O_RDONLY);
                if(fd == -1){ // ha habido un error abriendo el fichero
                    fprintf(stderr,"%s: Error. %s\n",linea -> redirect_input, strerror(errno));
                    exit(1);
                }
                dup2(fd, 0); //redirigimos la lectura
                close(fd);
            }
            if(anterior != -1){//leemos el pipe de detras
                dup2(anterior, 0);
                close(anterior);
            }
            if(i < linea -> ncommands - 1){// dirigimos al siguiente pipe
                dup2(tubo[1], 1);
                close(tubo[0]);
                close(tubo[1]);
            }
            else{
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
            }
            execv(linea -> commands[i].filename, linea -> commands[i].argv);//convertimos el hijo en el mandato
            // se ejecutan solo si falla "execv"
            fprintf(stderr,"Error: %s\n",strerror(errno));
            exit(1);
        }
        else{
            pids[i] = pid; // guardamos el PID del hijo
            if(anterior != -1){ // el hijo ya tiene la copia del pipe
                close(anterior); 
            }
            if(i < linea -> ncommands - 1){ // la shell cierra el pipe de escritura
                close(tubo[1]);
                anterior = tubo[0]; // guardamos el pipe de lectura
            }
        }
    }
    if(linea -> background){
        if(i >0){
            printf("[%d]\n",pids[i - 1]);
            anadirTrabajo(pids, i , texto, ACTIVO);
        }
        else{
            free(pids);
        }
    }
    else{
        numProcesos = i;
        parado = 0;
        for(; i > 0; i--){//esperamos a todos los hijos para que ninguno se quede zombie por ahi 
            waitpid(pids[i-1], &estado, WUNTRACED);
            if(WIFSTOPPED(estado)){
                parado = 1;
            }
            else{
                pids[i - 1] = 0; 
            }
        }
        flagFg = 0;//
        if(parado){
            anadirTrabajo(pids, numProcesos, texto, PARADO);
            printf("[%d] Parado %s\n", trabajos[contadorTrabajos - 1].id, texto);
        }
        else{
            free(pids);//liberamos la memoria de los pids reservada 
        }
    }
}
//MANDATOS INTERNOS
void mandatoCd(tline *linea){
    char *ruta;//donde vamos a ser redirigidos
    char actual[SIZE];// ruta del directorio actual

    if(linea->ncommands > 1){//el mandato cd no puede ir con pipes, vuelve con el return
        fprintf(stderr,"cd no puedo ir con pipes\n");
        return;
    }
    switch(linea->commands[0].argc){
        case 1://si solo han metido cd redirige a la carpeta HOME
            ruta = getenv("HOME");
            if(ruta == NULL){//miramos si ruta existe
                fprintf(stderr, "La ruta de HOME no existe\n");
                return;
            }
            break;
        case 2://si tiene cd y algo mas lo guardamos en ruta
            ruta = linea->commands[0].argv[1];
            break;
        default:
            fprintf(stderr,"no pueden haber más de 2 argumentos\n");//no pueden haber mas de dos argumentos
            return;
    }
    if(chdir(ruta) == -1){//intentamos cambiar el directorio
        fprintf(stderr, "%s: Error. %s\n", ruta, strerror(errno));//si nos ha dado fallo, escribimos el directorio y el motivo del fallo
        return;
    }
    if(getcwd(actual, SIZE) != NULL){//guardamos en actual la ruta absolutaa del mismo directorio
        printf("%s\n", actual);//mostramos el directorio
    }
}

void mandatoUmask(tline *linea){
    mode_t mascara;//la mascar en si
    long valor;//cifra octal
    int i;

    if(linea->ncommands>1){//no pueden haber pipes, y las pipes se dan cuando hay mas de un argumento
        fprintf(stderr,"umask: No se puede usar con pipes\n");
        return;
    }
    switch(linea->commands[0].argc){
        case 1://si solo pone mask es la mascara actual
            mascara = umask(0);//como umask devuelve la de antes, la ponemos a 0 para que nos de la anterior
            umask(mascara);
            printf("%04o\n", mascara);//imprime en octal la mascara
            break;
        case 2://cambiamos el umask al numero del segundo argumento
            valor = 0;//pasamos de texto a octal
            for(i = 0; linea->commands[0].argv[1][i] != '\0'; i++){
                if(linea->commands[0].argv[1][i] < '0' || linea->commands[0].argv[1][i] > '7'){
                    fprintf(stderr,"No es un numero octal valido\n");
                    return;
                }
                valor = valor * 8 + (linea->commands[0].argv[1][i] - '0');//construimos el número octal
                if(valor > 0777){//miramos que no se pase del máximo permisos
                    fprintf(stderr,"No es un número octal válido\n");
                    return;
                }
            }
            umask(valor);//actualizamos el nuevo umask
            break;
        default:
            fprintf(stderr,"No pueden haber tantos argumentos\n");//no pueden haber mas de dos argumentos con umask
            return;
    }
}

void mandatoJobs(tline *linea){
    int i;
    char *estado;
    char *marca;
    
    if(linea->ncommands > 1){//el mandato jobs no puede ir con pipes, vuelve con el return
        fprintf(stderr,"jobs no puedo ir con pipes\n");
        return;
    }
    revisarTrabajos();
    for(i = 0; i < contadorTrabajos; i++){
        if(trabajos[i].estado == ACTIVO){
            estado = "Activo";
        }
        else{
            estado = "Parado";
        }
        if(i == contadorTrabajos - 1){
            marca = "+";
        }
        else if (i == contadorTrabajos - 2){
            marca = "-";
        }
        else{
            marca = " ";
        }
        printf("[%d]%s  %s   %s\n", trabajos[i].id, marca, estado, trabajos[i].texto);
    }
}

void mandatoBg(tline *linea){
    int i, j;
    int pos = -1; // posicion del trabajo que se va a reanudar
    int id;  // numero d trabajo que indica el usuario

    if(linea->ncommands > 1){//el mandato bg no puede ir con pipes, vuelve con el return
        fprintf(stderr,"bg no puedo ir con pipes\n");
        return;
    }
    revisarTrabajos();
    if(linea -> commands[0].argc == 1){
        for(i = contadorTrabajos - 1; i >= 0 && pos == -1; i--){
            if(trabajos[i].estado == PARADO){
                pos = i;
            }
        }
    }
    else if(linea -> commands[0].argc == 2){
        id = atoi(linea -> commands[0].argv[1]);
        for(i = 0; i < contadorTrabajos && pos == -1; i++){
            if(trabajos[i].id == id){
                pos = i;
            }
        }
    }
    else{
        fprintf(stderr,"El mandato bg tiene demasiados argumentos\n");
        return;
    }
    if(pos == -1){
        fprintf(stderr,"No hay ningún trabajo a reanudar\n");
        return;
    }
    if(trabajos[pos].estado != PARADO){
        fprintf(stderr,"El trabajo %d ya esta ejecutándose\n",trabajos[pos].id);
        return;
    }
    for(j = 0; j < trabajos[pos].numPids; j++){
        if(trabajos[pos].pids[j] != 0){
            kill(trabajos[pos].pids[j], SIGCONT); // reanudamos los q siguen vivos
        }
    }
    trabajos[pos].estado = ACTIVO;
    printf("[%d] %s\n", trabajos[pos].id, trabajos[pos].texto);
}


void directorSenal(int sig){//
    (void) sig;//
    printf("\n");//
    if(flagFg == 0){//
        printf("msh> ");//
    }//NUEVO
    fflush(stdout);//NUEVO
}

void anadirTrabajo(pid_t *pids, int numPids, char *texto, int estado){
    int j;
    if(contadorTrabajos == MAXTRABAJOS){
        fprintf(stderr,"No se pueden guardar más trabajos\n");
        free(pids);
        return;
    }
    trabajos[contadorTrabajos].texto = strdup(texto);
    if(trabajos[contadorTrabajos].texto == NULL){
        fprintf(stderr,"Error de memoria: %s\n",strerror(errno));
        exit(1);//error irrecuperable
    }
    trabajos[contadorTrabajos].id = siguienteId;
    trabajos[contadorTrabajos].pids = pids;
    trabajos[contadorTrabajos].numPids = numPids;
    trabajos[contadorTrabajos].vivos = 0;
    for(j = 0; j < numPids; j++){//contamos solo los procesos que siguen vivos
        if(pids[j] != 0){
            trabajos[contadorTrabajos].vivos++;
        }
    }
    trabajos[contadorTrabajos].estado = estado;
    contadorTrabajos++;
    siguienteId++;
}

void revisarTrabajos(){
    int i;
    int j;
    for(i = 0; i < contadorTrabajos; i++){
        for(j=0; j < trabajos[i].numPids; j++){
            if(trabajos[i].pids[j] != 0){
                if(waitpid(trabajos[i].pids[j], NULL, WNOHANG) == trabajos[i].pids[j]){
                    trabajos[i].pids[j] = 0;
                    trabajos[i].vivos--;
                }
            }
        }
        if(trabajos[i].vivos == 0){
            printf("[%d] Terminado: %s\n", trabajos[i].id, trabajos[i].texto);
            free(trabajos[i].pids);
            free(trabajos[i].texto);
            for(j = i; j < contadorTrabajos - 1; j++){
                trabajos[j] = trabajos[j + 1];
            }
            contadorTrabajos--;
            i--;
        }
    }
}
