#include <stdio.h>
#include <stdlib.h>

int global_initialized = 100;
int global_uninitialized;

static int static_initialized = 200;
static int static_uninitialized;

static const char *literal = "Computer Systems";

int function(void)
{
    return 42;
}

int main(void)
{
    int local = 300;
    int *heap = malloc(sizeof(int));

    if (heap == NULL) {
        return 1;
    }
    *heap = 400;

    printf("Code/function:           %p\n", (void *)function);
    printf("Global initialized:      %p\n", (void *)&global_initialized);
    printf("Global uninitialized:    %p\n", (void *)&global_uninitialized);
    printf("Static initialized:      %p\n", (void *)&static_initialized);
    printf("Static uninitialized:    %p\n", (void *)&static_uninitialized);
    printf("String literal:          %p\n", (const void *)literal);
    printf("Heap allocation:         %p\n", (void *)heap);
    printf("Stack/local:             %p\n", (void *)&local);

    free(heap);

    return 0;
}
