/*
    Offline CLI benchmarks for vesc_tool_cli (BUILD_CLI only).
*/

#ifndef CLIBENCH_H
#define CLIBENCH_H

#include <QString>
#include <QStringList>

class CliBench
{
public:
    struct Options {
        QStringList cases;
        int warmup = 3;
        int samples = 20;
        bool json = false;
        bool listOnly = false;
        bool withArchive = false;
        QString flameCase;
        QString flameOutDir = "cli/bench/flamegraphs";
        int flameFreq = 997;
        QString heapCase;
        QString heapOutDir = "cli/bench/heaptracks";
    };

    static int run(const Options &opt);
};

#endif // CLIBENCH_H
