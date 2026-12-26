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

#include <QCoreApplication>
#include <QtConcurrent>

#include "helpersession.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto helper = app.arguments().at(1);
    {
        HelperSession session(helper, {"--session"});
        if (session.request({"true"}, false).code != 0) {
            return 1;
        }
        auto worker = QtConcurrent::run([&session] {
            for (int i = 0; i < 10; ++i) {
                const QString name = QStringLiteral("unknown\n%1").arg(i);
                const auto reply = session.request({name}, true);
                if (reply.code != 127 || !reply.output.isEmpty() || !reply.errors.contains(name.toUtf8())) {
                    return false;
                }
            }
            return true;
        });
        const auto invalid = session.request({"systemctl", "start", "--invalid"}, false);
        const auto success = session.request({"true"}, false);
        if (!worker.result() || invalid.code != 1 || invalid.errors.isEmpty()
            || success.code != 0 || !success.errors.isEmpty()) {
            return 2;
        }
    }
    // A status query can return useful output even with a nonzero exit code.
    {
        HelperSession status("/bin/sh", {"-c", R"(read -r request
printf '3 6 4\nline1\nwarn'
read -r request
printf '0 0 0\n'
read -r request)"});
        const auto reply = status.request({"status"}, false);
        if (reply.code != 3 || reply.output != "line1\n" || reply.errors != "warn"
            || status.request({"true"}, true).code != 0) {
            return 3;
        }
    }
    // A one-shot helper exits without sending a frame. Never reuse that connection.
    HelperSession disconnected(helper, {"true"});
    if (disconnected.request({"true"}, false).code != -1 || disconnected.request({"true"}, true).code != -1) {
        return 4;
    }
    return 0;
}
