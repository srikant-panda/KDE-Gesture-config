/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "commandvalidator.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace CommandValidator
{
ValidationResult validate(const QString &rawCommand)
{
    const QString trimmed = rawCommand.trimmed();
    if (trimmed.isEmpty()) {
        return {false, {}, {}, QStringLiteral("Command is empty.")};
    }

    if (trimmed.size() > 512) {
        return {false, {}, {}, QStringLiteral("Command exceeds maximum allowed length (512 characters).")};
    }

    // Reject shell metacharacters so commands are never structured as shell pipelines/chains.
    static const QString kForbiddenChars = QStringLiteral(";&|`$()<>\r\n");
    for (const QChar ch : trimmed) {
        if (ch == QLatin1Char('\0') || kForbiddenChars.contains(ch)) {
            return {false, {}, {}, QStringLiteral("Command contains disallowed shell metacharacter '%1'.").arg(ch)};
        }
    }

    const QStringList parts = QProcess::splitCommand(trimmed);
    if (parts.isEmpty()) {
        return {false, {}, {}, QStringLiteral("Could not parse executable and arguments.")};
    }

    const QString executableInput = parts.first();
    const QStringList args = parts.mid(1);

    QString resolved;
    const QFileInfo directInfo(executableInput);
    if (directInfo.isAbsolute()) {
        if (!directInfo.exists() || !directInfo.isFile() || !directInfo.isExecutable()) {
            return {false, {}, {}, QStringLiteral("Executable not found or not executable: %1").arg(executableInput)};
        }
        resolved = directInfo.canonicalFilePath();
    } else {
        resolved = QStandardPaths::findExecutable(executableInput);
        if (resolved.isEmpty()) {
            return {false, {}, {}, QStringLiteral("Executable not found in PATH: %1").arg(executableInput)};
        }
    }

    // Refuse running raw shell interpreters directly to preserve no-shell execution guarantees.
    const QString baseName = QFileInfo(resolved).fileName();
    static const QStringList kDisallowedShells = {
        QStringLiteral("sh"),
        QStringLiteral("bash"),
        QStringLiteral("zsh"),
        QStringLiteral("fish"),
        QStringLiteral("dash"),
        QStringLiteral("ksh"),
        QStringLiteral("csh"),
        QStringLiteral("tcsh"),
    };
    if (kDisallowedShells.contains(baseName)) {
        return {false, {}, {}, QStringLiteral("Direct shell interpreter invocation (%1) is disallowed.").arg(baseName)};
    }

    return {true, resolved, args, {}};
}
} // namespace CommandValidator
