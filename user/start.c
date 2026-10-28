#include <app.h>
#include <userlib.h>

void user_start_c(long argc, char **argv)
{
    int status = user_main(argc, argv);

    user_exit(status);
}
