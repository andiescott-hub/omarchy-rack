#pragma once

#include <QStringList>

namespace Cli {
bool isHeadlessCommand(int argc, char *argv[]);
int runHeadless(const QStringList &args);
void printHelp();
} // namespace Cli
