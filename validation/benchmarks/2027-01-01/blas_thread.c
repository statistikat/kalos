#include <dlfcn.h>
void inspect_thread_count(char **path, int *n){
    void *handle = dlopen(*path, RTLD_NOLOAD|RTLD_LAZY);
    if(!handle){ *n = -1; return; }
    int (*get)(void) = dlsym(handle,"openblas_get_num_threads");
    void (*set)(int) = dlsym(handle,"openblas_set_num_threads");
    if (get && set) {
        if(*n>0)set(*n);
        *n=get();
    } else *n=-2;
    dlclose(handle);
}
