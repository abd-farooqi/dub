#pragma once

#include <QString>
#include <QStringList>

class Backend;

namespace DubCli {

// Installs the bundled Dub agent skill (:/skill/SKILL.md) atomically into
// <targetBaseDir>/dub/SKILL.md (defaults to ~/.agents/skills).
bool installBundledSkill(const QString &targetBaseDir, QString *installedPathOut = nullptr,
                         QString *errorOut = nullptr);

// Parses and executes CLI subcommands: swap, edit, batch, skill.
int run(const QStringList &arguments);

} // namespace DubCli
