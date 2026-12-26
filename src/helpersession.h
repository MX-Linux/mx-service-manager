/**********************************************************************
 *
 **********************************************************************
 * Copyright (C) 2026 MX Authors
 *
 * Authors: Adrian <adrian@mxlinux.org>
 *          MX Linux <http://mxlinux.org>
 *
 * This is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this package. If not, see <http://www.gnu.org/licenses/>.
 **********************************************************************/
#pragma once

#include <QProcess>
#include <QThread>

class HelperSession
{
    Q_DISABLE_COPY(HelperSession)
public:
    struct Reply {
        int code = -1;
        QByteArray output;
        QByteArray errors;
    };

    HelperSession(const QString &program, const QStringList &arguments);
    ~HelperSession();
    [[nodiscard]] Reply request(const QStringList &arguments, bool waitForFinish);
    [[nodiscard]] static HelperSession *instance() { return current; }

private:
    [[nodiscard]] Reply exchange(const QByteArray &request);
    inline static HelperSession *current = nullptr;
    QThread thread;
    QProcess process;
    bool available = true;
    bool awaitingAuthentication = true;
};
