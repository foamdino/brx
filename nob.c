// SPDX-License-Identifier: 0BSD
// brx build script
// Bootstrap: ./bootstrap.sh (fetches vendor/nob.h, builds ./nob)
// Subsequent: ./nob  (nob rebuilds itself if nob.c changes)

#define NOB_IMPLEMENTATION
#include "vendor/nob.h"

int main(int argc, char **argv)
{
    NOB_GO_REBUILD_URSELF(argc, argv);

    if (!nob_mkdir_if_not_exists("build")) return 1;

    Nob_Cmd cmd = {0};
    nob_cmd_append(&cmd, "cc", "-std=c99", "-Wall", "-Wextra", "-O2",
                   "-o", "build/brx", "src/brx.c");
    if (!nob_cmd_run(&cmd)) return 1;

    return 0;
}
