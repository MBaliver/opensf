/* sfsetscen IN.Ssv OUT.Ssv SCENARIO [SPAWN [MINES]]: copies a save and moves it to another scenario / spawn point (and sets the mines carried)
 * (the difftest harness builds a save for each area from the seed save with it). */
#include <stdio.h>
#include <stdlib.h>
#include "ssv.h"
#include "ssv_write.h"
int main(int argc, char **argv) {
    sf_ssv s;
    if (argc < 4 || sf_ssv_load(&s, argv[1])) return 1;
    s.scenario_id = atoi(argv[3]);
    s.spawn_id = argc > 4 ? atoi(argv[4]) : 0;
    if (argc > 5) s.mines = atoi(argv[5]);
    return sf_ssv_save(&s, argv[2]) ? 2 : 0;
}
