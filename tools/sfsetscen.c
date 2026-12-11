/* sfsetscen IN.Ssv OUT.Ssv SCENARIO_ID [SPAWN_ID [MINES]]: copies a save and sets the scenario it resumes in (decimal id, e.g.
 * 0 for 00000000, 1 for 00000001, 1000000 for 01000000) and the spawn. A scratch tool for the difftest seeds: the
 * harness starts both the original and OpenSF from "$DIFFTEST_WORK/seed/0000.Ssv", and a scenario that needs a town
 * writes that file with this first (tools/difftest/README.md). */
#include <stdio.h>
#include <stdlib.h>

#include "ssv.h"
#include "ssv_write.h"

int main(int argc, char **argv) {
    sf_ssv s;
    if (argc < 4) {
        fprintf(stderr, "usage: sfsetscen IN.Ssv OUT.Ssv SCENARIO_ID [SPAWN_ID [MINES]]\n");
        return 2;
    }
    if (sf_ssv_load(&s, argv[1])) {
        fprintf(stderr, "sfsetscen: cannot read %s\n", argv[1]);
        return 1;
    }
    s.scenario_id = atoi(argv[3]);
    s.spawn_id = argc > 4 ? atoi(argv[4]) : 0;
    if (argc > 5) s.mines = atoi(argv[5]); /* the mines carried */
    if (sf_ssv_save(&s, argv[2])) {
        fprintf(stderr, "sfsetscen: cannot write %s\n", argv[2]);
        return 1;
    }
    sf_ssv_free(&s);
    return 0;
}
