#include "options.h"
#include "analyzer.h"

int main(int argc, char** argv) {
    Options opt;
    if (!parseOptions(argc, argv, opt)) return 1;
    Analyzer an(opt);
    return an.run();
}
