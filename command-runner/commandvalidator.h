/*
    SPDX-FileCopyrightText: 2026 Srikant Panda

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QString>
#include <QStringList>

namespace CommandValidator
{
struct ValidationResult
{
    bool valid = false;
    QString program;
    QStringList arguments;
    QString error;
};

ValidationResult validate(const QString &rawCommand);
} // namespace CommandValidator
