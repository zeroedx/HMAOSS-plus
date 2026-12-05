#include "hma_watch.h"
#include <cstdio>

int main(int argc, char* argv[]) {
    if (argc != 3) return 2;
    return uid_filter::hma::watch_changes(argv[1], argv[2], [] {
        return std::puts("refresh") >= 0 && std::fflush(stdout) == 0;
    });
}
