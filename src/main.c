#include "config.h"
#include "machine.h"

int main(int argc, char **argv)
{
    isbc_config_t cfg;
    isbc_machine_t machine;

    isbc_config_init(&cfg);
    if (!isbc_config_apply_cli(&cfg, argc, argv))
        return 1;

    isbc_machine_init(&machine, &cfg);
    if (!isbc_machine_load(&machine)) {
        isbc_machine_destroy(&machine);
        return 1;
    }

    if (!isbc_machine_run(&machine)) {
        isbc_machine_destroy(&machine);
        return 1;
    }

    isbc_machine_destroy(&machine);
    return 0;
}
