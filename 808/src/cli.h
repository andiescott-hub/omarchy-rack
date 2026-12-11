#pragma once

#include <QStringList>

class Cli {
public:
    static bool isHeadlessCommand(int argc, char *argv[]);
    static int runHeadless(const QStringList &args);
    static void printHelp();
};
